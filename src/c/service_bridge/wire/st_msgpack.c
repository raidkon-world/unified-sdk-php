#include "st_msgpack.h"

#define ST_MAX_BLOBS 128
static struct { uint32_t id; zend_string *data; } st_blobs[ST_MAX_BLOBS];
static uint32_t st_blob_count = 0;

zend_string *st_blob_get(uint32_t id)
{
	for (uint32_t i = 0; i < st_blob_count; i++) {
		if (st_blobs[i].id == id) return st_blobs[i].data;
	}
	return NULL;
}

void st_blobs_reset_inbound(void)
{
	for (uint32_t i = 0; i < st_blob_count; i++) {
		zend_string_release(st_blobs[i].data);
	}
	st_blob_count = 0;
}

static int st_blob_store(uint32_t id, zend_string *data)
{
	if (st_blob_count >= ST_MAX_BLOBS) return FAILURE;
	st_blobs[st_blob_count].id = id;
	st_blobs[st_blob_count].data = data;
	st_blob_count++;
	return SUCCESS;
}

static uint32_t st_blob_register_outbound(zend_string *bytes)
{
	static uint32_t next = 0;
	next++;
	st_blob_store(next, zend_string_copy(bytes));
	return next;
}

static int zg_frame_write(int fd, uint8_t type, const uint8_t *body, size_t body_len);
static int zg_frame_read(int fd, uint8_t *type_out, uint8_t **body_out, size_t *body_len_out);
static int zg_mp_unpack_ctrl(const uint8_t *in, size_t in_len, const char *expect_op, zval *body_out);
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>

static int mp_append(uint8_t **buf, size_t *cap, size_t *len, const void *data, size_t n)
{
	if (*len + n > *cap) {
		size_t nc = (*cap == 0) ? 256 : *cap * 2;
		while (nc < *len + n) nc *= 2;
		uint8_t *nb = realloc(*buf, nc);
		if (!nb) return FAILURE;
		*buf = nb;
		*cap = nc;
	}
	memcpy(*buf + *len, data, n);
	*len += n;
	return SUCCESS;
}

static int mp_pack_uint64(uint8_t **buf, size_t *cap, size_t *len, uint64_t v)
{
	uint8_t b[9];
	if (v <= 127) {
		b[0] = (uint8_t)v;
		return mp_append(buf, cap, len, b, 1);
	}
	if (v <= 0xff) {
		b[0] = 0xcc; b[1] = (uint8_t)v;
		return mp_append(buf, cap, len, b, 2);
	}
	if (v <= 0xffff) {
		b[0] = 0xcd;
		b[1] = (uint8_t)(v >> 8);
		b[2] = (uint8_t)v;
		return mp_append(buf, cap, len, b, 3);
	}
	if (v <= 0xffffffffU) {
		b[0] = 0xce;
		b[1] = (uint8_t)(v >> 24);
		b[2] = (uint8_t)(v >> 16);
		b[3] = (uint8_t)(v >> 8);
		b[4] = (uint8_t)v;
		return mp_append(buf, cap, len, b, 5);
	}
	b[0] = 0xcf;
	for (int i = 0; i < 8; i++) b[1 + i] = (uint8_t)(v >> (56 - i * 8));
	return mp_append(buf, cap, len, b, 9);
}

static int mp_pack_str(uint8_t **buf, size_t *cap, size_t *len, const char *s, size_t slen)
{
	if (slen <= 31) {
		uint8_t h = 0xa0 | (uint8_t)slen;
		if (mp_append(buf, cap, len, &h, 1) == FAILURE) return FAILURE;
	} else if (slen <= 0xff) {
		uint8_t h[2] = {0xd9, (uint8_t)slen};
		if (mp_append(buf, cap, len, h, 2) == FAILURE) return FAILURE;
	} else if (slen <= 0xffff) {
		uint8_t h[3] = {0xda, (uint8_t)(slen >> 8), (uint8_t)slen};
		if (mp_append(buf, cap, len, h, 3) == FAILURE) return FAILURE;
	} else {
		return FAILURE;
	}
	return mp_append(buf, cap, len, s, slen);
}

static int mp_pack_bin(uint8_t **buf, size_t *cap, size_t *len, const char *s, size_t slen)
{
	uint8_t h[5];
	if (slen <= 0xff) {
		h[0] = 0xc4; h[1] = (uint8_t)slen;
		if (mp_append(buf, cap, len, h, 2) == FAILURE) return FAILURE;
	} else if (slen <= 0xffff) {
		h[0] = 0xc5;
		h[1] = (uint8_t)(slen >> 8);
		h[2] = (uint8_t)slen;
		if (mp_append(buf, cap, len, h, 3) == FAILURE) return FAILURE;
	} else {
		return FAILURE;
	}
	return mp_append(buf, cap, len, s, slen);
}

static int mp_pack_zval(uint8_t **buf, size_t *cap, size_t *len, zval *zv);

static int mp_pack_array(uint8_t **buf, size_t *cap, size_t *len, zval *zv)
{
	HashTable *ht = Z_ARRVAL_P(zv);
	uint32_t n = zend_hash_num_elements(ht);
	if (n <= 15) {
		uint8_t h = 0x90 | (uint8_t)n;
		if (mp_append(buf, cap, len, &h, 1) == FAILURE) return FAILURE;
	} else if (n <= 0xffff) {
		uint8_t h[3] = {0xdc, (uint8_t)(n >> 8), (uint8_t)n};
		if (mp_append(buf, cap, len, h, 3) == FAILURE) return FAILURE;
	} else {
		return FAILURE;
	}
	zval *val;
	ZEND_HASH_FOREACH_VAL(ht, val) {
		if (mp_pack_zval(buf, cap, len, val) == FAILURE) return FAILURE;
	} ZEND_HASH_FOREACH_END();
	return SUCCESS;
}

static int mp_pack_map(uint8_t **buf, size_t *cap, size_t *len, zval *zv)
{
	HashTable *ht = Z_ARRVAL_P(zv);
	uint32_t n = zend_hash_num_elements(ht);
	if (n <= 15) {
		uint8_t h = 0x80 | (uint8_t)n;
		if (mp_append(buf, cap, len, &h, 1) == FAILURE) return FAILURE;
	} else if (n <= 0xffff) {
		uint8_t h[3] = {0xde, (uint8_t)(n >> 8), (uint8_t)n};
		if (mp_append(buf, cap, len, h, 3) == FAILURE) return FAILURE;
	} else {
		return FAILURE;
	}
	zend_string *key;
	zval *val;
	ZEND_HASH_FOREACH_STR_KEY_VAL(ht, key, val) {
		if (!key) continue;
		if (ZSTR_LEN(key) == 5 && memcmp(ZSTR_VAL(key), "@blob", 5) == 0 && Z_TYPE_P(val) == IS_LONG) {
			uint8_t ah = 0x92;
			if (mp_append(buf, cap, len, &ah, 1) == FAILURE) return FAILURE;
			if (mp_pack_str(buf, cap, len, "@blob", 5) == FAILURE) return FAILURE;
			if (mp_pack_uint64(buf, cap, len, (uint64_t)Z_LVAL_P(val)) == FAILURE) return FAILURE;
			continue;
		}
		if (mp_pack_str(buf, cap, len, ZSTR_VAL(key), ZSTR_LEN(key)) == FAILURE) return FAILURE;
		if (mp_pack_zval(buf, cap, len, val) == FAILURE) return FAILURE;
	} ZEND_HASH_FOREACH_END();
	return SUCCESS;
}

static int mp_pack_zval(uint8_t **buf, size_t *cap, size_t *len, zval *zv)
{
	switch (Z_TYPE_P(zv)) {
	case IS_NULL: {
		uint8_t c = 0xc0;
		return mp_append(buf, cap, len, &c, 1);
	}
	case IS_TRUE:
	case IS_FALSE: {
		uint8_t c = Z_TYPE_P(zv) == IS_TRUE ? 0xc3 : 0xc2;
		return mp_append(buf, cap, len, &c, 1);
	}
	case IS_LONG:
		return mp_pack_uint64(buf, cap, len, (uint64_t)Z_LVAL_P(zv));
	case IS_DOUBLE: {
		uint8_t c = 0xcb;
		if (mp_append(buf, cap, len, &c, 1) == FAILURE) return FAILURE;
		double d = Z_DVAL_P(zv);
		return mp_append(buf, cap, len, &d, 8);
	}
	case IS_STRING:
		return mp_pack_str(buf, cap, len, Z_STRVAL_P(zv), Z_STRLEN_P(zv));
	case IS_ARRAY: {
		if (zend_array_is_list(Z_ARRVAL_P(zv))) {
			HashTable *ht = Z_ARRVAL_P(zv);
			if (zend_hash_num_elements(ht) == 2) {
				zval *a = zend_hash_index_find(ht, 0);
				zval *b = zend_hash_index_find(ht, 1);
				if (a && b && Z_TYPE_P(a) == IS_STRING && Z_STRLEN_P(a) == 5 &&
					memcmp(Z_STRVAL_P(a), "@blob", 5) == 0 && Z_TYPE_P(b) == IS_LONG) {
					uint8_t ah = 0x92;
					if (mp_append(buf, cap, len, &ah, 1) == FAILURE) return FAILURE;
					if (mp_pack_str(buf, cap, len, "@blob", 5) == FAILURE) return FAILURE;
					return mp_pack_uint64(buf, cap, len, (uint64_t)Z_LVAL_P(b));
				}
			}
			return mp_pack_array(buf, cap, len, zv);
		}
		return mp_pack_map(buf, cap, len, zv);
	}
	default:
		return FAILURE;
	}
}

int zg_send_blobs_for_array(int fd, zval *arr, uint32_t *next_id)
{
	if (Z_TYPE_P(arr) != IS_ARRAY) return SUCCESS;
	zend_string *key;
	zval *val;
	ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(arr), key, val) {
		if (val && Z_TYPE_P(val) == IS_STRING && Z_STRLEN_P(val) > ST_BLOB_INLINE_MAX) {
			uint32_t id = ++(*next_id);
			size_t slen = Z_STRLEN_P(val);
			uint8_t hdr[12];
			hdr[0] = id; hdr[1] = id>>8; hdr[2] = id>>16; hdr[3] = id>>24;
			uint64_t sz = slen;
			hdr[4]=sz; hdr[5]=sz>>8; hdr[6]=sz>>16; hdr[7]=sz>>24;
			hdr[8]=sz>>32; hdr[9]=sz>>40; hdr[10]=sz>>48; hdr[11]=sz>>56;
			uint8_t *body = malloc(12 + slen);
			if (!body) return FAILURE;
			memcpy(body, hdr, 12);
			memcpy(body+12, Z_STRVAL_P(val), slen);
			zg_frame_write(fd, ST_FRAME_BLOB_STREAM, body, 12 + slen);
			free(body);
		}
	} ZEND_HASH_FOREACH_END();
	return SUCCESS;
}

int zg_mp_pack_ctrl(const char *op, const char *dir, uint64_t seq, zval *body_zv, uint8_t **out, size_t *out_len)
{
	uint8_t *buf = NULL;
	size_t cap = 0, len = 0;
	if (mp_append(&buf, &cap, &len, "\x85", 1) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "v", 1) == FAILURE) goto fail;
	if (mp_pack_uint64(&buf, &cap, &len, 1) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "op", 2) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, op, strlen(op)) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "seq", 3) == FAILURE) goto fail;
	if (mp_pack_uint64(&buf, &cap, &len, seq) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "dir", 3) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, dir, strlen(dir)) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "body", 4) == FAILURE) goto fail;
	if (!body_zv || Z_TYPE_P(body_zv) != IS_ARRAY) {
		uint8_t m = 0x80;
		if (mp_append(&buf, &cap, &len, &m, 1) == FAILURE) goto fail;
	} else {
		if (mp_pack_map(&buf, &cap, &len, body_zv) == FAILURE) goto fail;
	}
	*out = buf;
	*out_len = len;
	return SUCCESS;
fail:
	free(buf);
	return FAILURE;
}

static const uint8_t *mp_read(const uint8_t *p, const uint8_t *end, zval *zv);

static const uint8_t *mp_read_map(const uint8_t *p, const uint8_t *end, uint32_t n, zval *zv)
{
	array_init(zv);
	for (uint32_t i = 0; i < n; i++) {
		zval key, val;
		p = mp_read(p, end, &key);
		if (!p) return NULL;
		p = mp_read(p, end, &val);
		if (!p) { zval_ptr_dtor(&key); return NULL; }
		if (Z_TYPE(key) == IS_STRING) {
			zend_hash_update(Z_ARRVAL_P(zv), Z_STR(key), &val);
		}
		zval_ptr_dtor(&key);
	}
	return p;
}

static const uint8_t *mp_read_array(const uint8_t *p, const uint8_t *end, uint32_t n, zval *zv)
{
	array_init(zv);
	for (uint32_t i = 0; i < n; i++) {
		zval val;
		p = mp_read(p, end, &val);
		if (!p) return NULL;
		zend_hash_next_index_insert(Z_ARRVAL_P(zv), &val);
	}
	return p;
}

static const uint8_t *mp_read(const uint8_t *p, const uint8_t *end, zval *zv)
{
	if (p >= end) return NULL;
	uint8_t c = *p++;
	if (c <= 0x7f) { ZVAL_LONG(zv, c); return p; }
	if ((c & 0xe0) == 0xa0) {
		size_t n = c & 0x1f;
		if (p + n > end) return NULL;
		ZVAL_STRINGL(zv, (char *)p, n);
		return p + n;
	}
	if (c == 0xc0) { ZVAL_NULL(zv); return p; }
	if (c == 0xc2) { ZVAL_FALSE(zv); return p; }
	if (c == 0xc3) { ZVAL_TRUE(zv); return p; }
	if (c == 0xc4) {
		if (p + 1 > end) return NULL;
		size_t n = p[0]; p++;
		if (p + n > end) return NULL;
		ZVAL_STRINGL(zv, (char *)p, n);
		return p + n;
	}
	if (c == 0xc5 && p + 2 <= end) {
		size_t n = ((size_t)p[0]<<8)|p[1]; p += 2;
		if (p + n > end) return NULL;
		ZVAL_STRINGL(zv, (char *)p, n);
		return p + n;
	}
	if (c == 0xc6 && p + 4 <= end) {
		size_t n = ((size_t)p[0]<<24)|((size_t)p[1]<<16)|((size_t)p[2]<<8)|p[3]; p += 4;
		if (p + n > end) return NULL;
		ZVAL_STRINGL(zv, (char *)p, n);
		return p + n;
	}
	if (c == 0xcc && p + 1 <= end) { ZVAL_LONG(zv, p[0]); return p + 1; }
	if (c == 0xcd && p + 2 <= end) { ZVAL_LONG(zv, (p[0]<<8)|p[1]); return p + 2; }
	if (c == 0xce && p + 4 <= end) {
		uint32_t v = ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
		ZVAL_LONG(zv, v); return p + 4;
	}
	if (c == 0xcf && p + 8 <= end) {
		uint64_t v = 0;
		for (int i = 0; i < 8; i++) v = (v<<8)|p[i];
		ZVAL_LONG(zv, (zend_long)v); return p + 8;
	}
	if (c == 0xd9 && p + 1 <= end) {
		size_t n = p[0]; p++;
		if (p + n > end) return NULL;
		ZVAL_STRINGL(zv, (char *)p, n);
		return p + n;
	}
	if (c == 0xda && p + 2 <= end) {
		size_t n = ((size_t)p[0]<<8)|p[1]; p += 2;
		if (p + n > end) return NULL;
		ZVAL_STRINGL(zv, (char *)p, n);
		return p + n;
	}
	if ((c & 0xf0) == 0x80) {
		return mp_read_map(p, end, c & 0x0f, zv);
	}
	if ((c & 0xf0) == 0x90) {
		return mp_read_array(p, end, c & 0x0f, zv);
	}
	if (c == 0xde && p + 2 <= end) {
		uint32_t n = ((uint32_t)p[0]<<8)|p[1]; p += 2;
		return mp_read_map(p, end, n, zv);
	}
	if (c == 0xdc && p + 2 <= end) {
		uint32_t n = ((uint32_t)p[0]<<8)|p[1]; p += 2;
		return mp_read_array(p, end, n, zv);
	}
	if (c == 0x92 && p < end) {
		zval a, b;
		p = mp_read(p, end, &a);
		if (!p) return NULL;
		p = mp_read(p, end, &b);
		if (!p) { zval_ptr_dtor(&a); return NULL; }
		if (Z_TYPE(a) == IS_STRING && Z_STRLEN(a) == 5 && memcmp(Z_STRVAL(a), "@blob", 5) == 0 && Z_TYPE(b) == IS_LONG) {
			zend_string *blob = st_blob_get((uint32_t)Z_LVAL(b));
			if (blob) {
				ZVAL_STR(zv, zend_string_init(ZSTR_VAL(blob), ZSTR_LEN(blob), 0));
			} else {
				ZVAL_EMPTY_STRING(zv);
			}
		} else {
			array_init(zv);
			zend_hash_next_index_insert(Z_ARRVAL_P(zv), &a);
			zend_hash_next_index_insert(Z_ARRVAL_P(zv), &b);
		}
		zval_ptr_dtor(&a);
		zval_ptr_dtor(&b);
		return p;
	}
	return NULL;
}

int zg_mp_unpack_body(const uint8_t *in, size_t in_len, zval *body_out)
{
	return zg_mp_unpack_ctrl(in, in_len, NULL, body_out);
}

int zg_mp_unpack_ctrl(const uint8_t *in, size_t in_len, const char *expect_op, zval *body_out)
{
	zval root;
	if (mp_read(in, in + in_len, &root) == NULL) return FAILURE;
	if (Z_TYPE(root) != IS_ARRAY) { zval_ptr_dtor(&root); return FAILURE; }
	zval *op = zend_hash_str_find(Z_ARRVAL(root), "op", 2);
	zval *dir = zend_hash_str_find(Z_ARRVAL(root), "dir", 3);
	zval *body = zend_hash_str_find(Z_ARRVAL(root), "body", 4);
	if (!op || Z_TYPE_P(op) != IS_STRING || !dir || Z_TYPE_P(dir) != IS_STRING || !body) {
		zval_ptr_dtor(&root);
		return FAILURE;
	}
	if (expect_op && strcmp(Z_STRVAL_P(op), expect_op) != 0) {
		zval_ptr_dtor(&root);
		return FAILURE;
	}
	if (strcmp(Z_STRVAL_P(dir), "go_to_php") != 0) {
		zval_ptr_dtor(&root);
		return FAILURE;
	}
	if (Z_TYPE_P(body) == IS_ARRAY) {
		ZVAL_ARR(body_out, zend_array_dup(Z_ARRVAL_P(body)));
	} else {
		ZVAL_COPY(body_out, body);
	}
	zval_ptr_dtor(&root);
	return SUCCESS;
}

int zg_frame_write(int fd, uint8_t type, const uint8_t *body, size_t body_len)
{
	uint8_t hdr[5];
	hdr[0] = type;
	hdr[1] = (uint8_t)body_len;
	hdr[2] = (uint8_t)(body_len >> 8);
	hdr[3] = (uint8_t)(body_len >> 16);
	hdr[4] = (uint8_t)(body_len >> 24);
	if (write(fd, hdr, 5) != 5) return FAILURE;
	if (body_len && write(fd, body, body_len) != (ssize_t)body_len) return FAILURE;
	return SUCCESS;
}

int zg_frame_read(int fd, uint8_t *type_out, uint8_t **body_out, size_t *body_len_out)
{
	uint8_t hdr[5];
	if (read(fd, hdr, 5) != 5) return FAILURE;
	*type_out = hdr[0];
	uint32_t ln = (uint32_t)hdr[1] | ((uint32_t)hdr[2]<<8) | ((uint32_t)hdr[3]<<16) | ((uint32_t)hdr[4]<<24);
	uint8_t *body = NULL;
	if (ln > 0) {
		body = malloc(ln);
		if (!body) return FAILURE;
		size_t got = 0;
		while (got < ln) {
			ssize_t n = read(fd, body + got, ln - got);
			if (n <= 0) { free(body); return FAILURE; }
			got += (size_t)n;
		}
	}
	*body_out = body;
	*body_len_out = ln;
	return SUCCESS;
}

int st_frame_write(int fd, uint8_t type, const uint8_t *body, size_t body_len)
{
	return zg_frame_write(fd, type, body, body_len);
}

#ifdef __linux__
#include <sys/socket.h>
#include <sys/mman.h>

static int st_read_blob_fd_msg(int fd, uint8_t *type_out, uint8_t **body_out, size_t *body_len_out)
{
	uint8_t buf[17];
	struct iovec iov;
	iov.iov_base = buf;
	iov.iov_len = sizeof(buf);
	char cmsgbuf[CMSG_SPACE(sizeof(int))];
	struct msghdr msg;
	memset(&msg, 0, sizeof(msg));
	msg.msg_iov = &iov;
	msg.msg_iovlen = 1;
	msg.msg_control = cmsgbuf;
	msg.msg_controllen = sizeof(cmsgbuf);
	if (recvmsg(fd, &msg, 0) <= 0) {
		return FAILURE;
	}
	if (buf[0] != ST_FRAME_BLOB_FD) {
		return FAILURE;
	}
	uint32_t id = (uint32_t)buf[5] | ((uint32_t)buf[6]<<8) | ((uint32_t)buf[7]<<16) | ((uint32_t)buf[8]<<24);
	uint64_t sz = (uint64_t)buf[9] | ((uint64_t)buf[10]<<8) | ((uint64_t)buf[11]<<16) | ((uint64_t)buf[12]<<24)
		| ((uint64_t)buf[13]<<32) | ((uint64_t)buf[14]<<40) | ((uint64_t)buf[15]<<48) | ((uint64_t)buf[16]<<56);
	int memfd = -1;
	for (struct cmsghdr *c = CMSG_FIRSTHDR(&msg); c; c = CMSG_NXTHDR(&msg, c)) {
		if (c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS) {
			memfd = *((int *)CMSG_DATA(c));
			break;
		}
	}
	if (memfd < 0) {
		return FAILURE;
	}
	void *map = mmap(NULL, (size_t)sz, PROT_READ, MAP_PRIVATE, memfd, 0);
	close(memfd);
	if (map == MAP_FAILED) {
		return FAILURE;
	}
	zend_string *s = zend_string_init((char *)map, (size_t)sz, 0);
	munmap(map, (size_t)sz);
	st_blob_store(id, s);
	zend_string_release(s);
	*type_out = ST_FRAME_BLOB_STREAM;
	uint8_t *raw = malloc(12);
	if (!raw) {
		return FAILURE;
	}
	memcpy(raw, buf + 5, 12);
	*body_out = raw;
	*body_len_out = 12;
	return SUCCESS;
}
#endif

int st_frame_read(int fd, uint8_t *type_out, uint8_t **body_out, size_t *body_len_out)
{
#ifdef __linux__
	uint8_t peek;
	if (recv(fd, &peek, 1, MSG_PEEK) == 1 && peek == ST_FRAME_BLOB_FD) {
		return st_read_blob_fd_msg(fd, type_out, body_out, body_len_out);
	}
#endif
	uint8_t ft;
	uint8_t *raw = NULL;
	size_t raw_len = 0;
	if (zg_frame_read(fd, &ft, &raw, &raw_len) == FAILURE) return FAILURE;
	if (ft == ST_FRAME_BLOB_STREAM && raw_len >= 12) {
		uint32_t id = (uint32_t)raw[0] | ((uint32_t)raw[1]<<8) | ((uint32_t)raw[2]<<16) | ((uint32_t)raw[3]<<24);
		size_t sz = (size_t)raw[4] | ((size_t)raw[5]<<8) | ((size_t)raw[6]<<16) | ((size_t)raw[7]<<24)
			| ((size_t)raw[8]<<32) | ((size_t)raw[9]<<40) | ((size_t)raw[10]<<48) | ((size_t)raw[11]<<56);
		if (raw_len >= 12 + sz) {
			zend_string *s = zend_string_init((char *)(raw + 12), sz, 0);
			st_blob_store(id, s);
		}
		free(raw);
		return st_frame_read(fd, type_out, body_out, body_len_out);
	}
	*type_out = ft;
	*body_out = raw;
	*body_len_out = raw_len;
	return SUCCESS;
}

int st_send_blobs_for_array(int fd, zval *arr, uint32_t *next_id)
{
	return zg_send_blobs_for_array(fd, arr, next_id);
}

int st_mp_pack_env(const char *op, const char *conn, uint64_t req, zval *body_zv, uint8_t **out, size_t *out_len)
{
	uint8_t *buf = NULL;
	size_t cap = 0, len = 0;
	if (mp_append(&buf, &cap, &len, "\x85", 1) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "v", 1) == FAILURE) goto fail;
	if (mp_pack_uint64(&buf, &cap, &len, 2) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "op", 2) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, op, strlen(op)) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "conn", 4) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, conn, strlen(conn)) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "req", 3) == FAILURE) goto fail;
	if (mp_pack_uint64(&buf, &cap, &len, req) == FAILURE) goto fail;
	if (mp_pack_str(&buf, &cap, &len, "body", 4) == FAILURE) goto fail;
	if (!body_zv || Z_TYPE_P(body_zv) != IS_ARRAY) {
		uint8_t m = 0x80;
		if (mp_append(&buf, &cap, &len, &m, 1) == FAILURE) goto fail;
	} else {
		if (mp_pack_map(&buf, &cap, &len, body_zv) == FAILURE) goto fail;
	}
	*out = buf;
	*out_len = len;
	return SUCCESS;
fail:
	free(buf);
	return FAILURE;
}

static void st_resolve_body_blobs(zval *body);

int st_mp_unpack_env(const uint8_t *in, size_t in_len, const char *expect_op,
	char *op_out, size_t op_cap, char *conn_out, size_t conn_cap,
	uint64_t *req_out, zval *body_out)
{
	zval root;
	if (mp_read(in, in + in_len, &root) == NULL) return FAILURE;
	if (Z_TYPE(root) != IS_ARRAY) { zval_ptr_dtor(&root); return FAILURE; }
	zval *op = zend_hash_str_find(Z_ARRVAL(root), "op", 2);
	zval *conn = zend_hash_str_find(Z_ARRVAL(root), "conn", 4);
	zval *req = zend_hash_str_find(Z_ARRVAL(root), "req", 3);
	zval *body = zend_hash_str_find(Z_ARRVAL(root), "body", 4);
	if (!op || Z_TYPE_P(op) != IS_STRING) {
		zval_ptr_dtor(&root);
		return FAILURE;
	}
	if (expect_op && strcmp(Z_STRVAL_P(op), expect_op) != 0) {
		zval_ptr_dtor(&root);
		return FAILURE;
	}
	if (op_out && op_cap > 0) {
		strncpy(op_out, Z_STRVAL_P(op), op_cap - 1);
		op_out[op_cap - 1] = '\0';
	}
	if (conn_out && conn_cap > 0 && Z_TYPE_P(conn) == IS_STRING) {
		strncpy(conn_out, Z_STRVAL_P(conn), conn_cap - 1);
		conn_out[conn_cap - 1] = '\0';
	}
	if (req_out && req) {
		if (Z_TYPE_P(req) == IS_LONG) {
			*req_out = (uint64_t)Z_LVAL_P(req);
		} else {
			*req_out = 0;
		}
	} else if (req_out) {
		*req_out = 0;
	}
	if (!body || Z_TYPE_P(body) == IS_NULL) {
		array_init(body_out);
	} else if (Z_TYPE_P(body) == IS_ARRAY) {
		ZVAL_ARR(body_out, zend_array_dup(Z_ARRVAL_P(body)));
		st_resolve_body_blobs(body_out);
	} else {
		ZVAL_COPY(body_out, body);
	}
	zval_ptr_dtor(&root);
	return SUCCESS;
}

static void st_resolve_body_blobs(zval *body)
{
	if (Z_TYPE_P(body) != IS_ARRAY) {
		return;
	}
	zend_string *key;
	zval *val;
	ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(body), key, val) {
		if (!val) {
			continue;
		}
		if (Z_TYPE_P(val) == IS_ARRAY && zend_array_is_list(Z_ARRVAL_P(val)) &&
			zend_hash_num_elements(Z_ARRVAL_P(val)) == 2) {
			zval *a = zend_hash_index_find(Z_ARRVAL_P(val), 0);
			zval *b = zend_hash_index_find(Z_ARRVAL_P(val), 1);
			if (a && b && Z_TYPE_P(a) == IS_STRING && Z_STRLEN_P(a) == 5 &&
				memcmp(Z_STRVAL_P(a), "@blob", 5) == 0 && Z_TYPE_P(b) == IS_LONG) {
				zend_string *blob = st_blob_get((uint32_t)Z_LVAL_P(b));
				zval out;
				if (blob) {
					ZVAL_STR(&out, zend_string_copy(blob));
				} else {
					ZVAL_EMPTY_STRING(&out);
				}
				if (key) {
					zend_hash_update(Z_ARRVAL_P(body), key, &out);
				}
			}
		}
	} ZEND_HASH_FOREACH_END();
	st_blobs_reset_inbound();
}
