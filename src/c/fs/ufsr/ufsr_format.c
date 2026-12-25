#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "Zend/zend_smart_str.h"
#include "Zend/zend_operators.h"
#include <math.h>
#include <string.h>

zend_class_entry *raidkon_ufsr_superblock_ce;
zend_class_entry *raidkon_ufsr_clusters_ce;

static int raidkon_ufsr_bits_for_count(int count)
{
	if (count <= 1) {
		return 1;
	}

	return (int) ceil(log((double) count) / log(2.0));
}

static bool raidkon_ufsr_parse_cluster_part(const char *part, int **out_sizes, int *out_count)
{
	char *copy;
	char *token;
	char *save;
	int cap = 8;
	int n = 0;

	*out_sizes = ecalloc(cap, sizeof(int));
	*out_count = 0;
	if (!part || part[0] == '\0') {
		return 1;
	}
	copy = estrdup(part);
	for (token = php_strtok_r(copy, ".", &save); token; token = php_strtok_r(NULL, ".", &save)) {
		if (token[0] == '\0') {
			continue;
		}
		if (n >= cap) {
			cap *= 2;
			*out_sizes = erealloc(*out_sizes, cap * sizeof(int));
		}
		(*out_sizes)[n++] = (int) strtol(token, NULL, 10);
	}
	efree(copy);
	*out_count = n;

	return n > 0;
}

void raidkon_ufsr_clusters_free(raidkon_ufsr_clusters_t *clusters)
{
	if (!clusters) {
		return;
	}
	if (clusters->dir_sizes_kib) {
		efree(clusters->dir_sizes_kib);
		clusters->dir_sizes_kib = NULL;
	}
	if (clusters->file_sizes_kib) {
		efree(clusters->file_sizes_kib);
		clusters->file_sizes_kib = NULL;
	}
	clusters->dir_count = 0;
	clusters->file_count = 0;
}

bool raidkon_ufsr_clusters_from_string(const char *raw, size_t raw_len, raidkon_ufsr_clusters_t *out)
{
	const char *semi;
	char *dir_part = NULL;
	char *file_part = NULL;
	bool ok = 0;

	memset(out, 0, sizeof(*out));
	if (!raw) {
		return 0;
	}
	semi = memchr(raw, ';', raw_len);
	if (semi) {
		size_t dir_len = (size_t) (semi - raw);
		dir_part = estrndup(raw, dir_len);
		file_part = estrdup(semi + 1);
	} else {
		dir_part = estrndup(raw, raw_len);
		file_part = estrdup("");
	}
	if (!raidkon_ufsr_parse_cluster_part(dir_part, &out->dir_sizes_kib, &out->dir_count)
		|| !raidkon_ufsr_parse_cluster_part(file_part, &out->file_sizes_kib, &out->file_count)) {
		goto done;
	}
	out->dun_bits = raidkon_ufsr_bits_for_count(out->dir_count);
	out->fun_bits = raidkon_ufsr_bits_for_count(out->file_count);
	ok = out->dir_count > 0 && out->file_count > 0;

done:
	efree(dir_part);
	efree(file_part);
	if (!ok) {
		raidkon_ufsr_clusters_free(out);
	}

	return ok;
}

bool raidkon_ufsr_clusters_from_image(raidkon_ufsr_image_object *img, const raidkon_ufsr_superblock_t *sb, raidkon_ufsr_clusters_t *out)
{
	zend_string *raw;

	raw = raidkon_ufsr_image_read(img, RAIDKON_UFSR_CLUSTERS_OFFSET, (int) sb->clusters_length);
	if (!raidkon_ufsr_clusters_from_string(ZSTR_VAL(raw), ZSTR_LEN(raw), out)) {
		zend_string_release(raw);

		return 0;
	}
	zend_string_release(raw);

	return 1;
}

static zend_string *raidkon_ufsr_format_cluster_part(int *sizes, int count)
{
	smart_str buf = {0};
	int i;

	for (i = 0; i < count; i++) {
		if (i > 0) {
			smart_str_appendl(&buf, ".", 1);
		}
		smart_str_append_long(&buf, sizes[i]);
	}
	smart_str_0(&buf);

	return buf.s;
}

zend_string *raidkon_ufsr_clusters_serialize(const raidkon_ufsr_clusters_t *clusters)
{
	zend_string *dir;
	zend_string *file;
	zend_string *out;
	size_t len;

	dir = raidkon_ufsr_format_cluster_part(clusters->dir_sizes_kib, clusters->dir_count);
	file = raidkon_ufsr_format_cluster_part(clusters->file_sizes_kib, clusters->file_count);
	len = ZSTR_LEN(dir) + 1 + ZSTR_LEN(file);
	out = zend_string_alloc(len, 0);
	memcpy(ZSTR_VAL(out), ZSTR_VAL(dir), ZSTR_LEN(dir));
	ZSTR_VAL(out)[ZSTR_LEN(dir)] = ';';
	memcpy(ZSTR_VAL(out) + ZSTR_LEN(dir) + 1, ZSTR_VAL(file), ZSTR_LEN(file));
	ZSTR_VAL(out)[len] = '\0';
	zend_string_release(dir);
	zend_string_release(file);

	return out;
}

// Обе функции вызываются из разбора страниц, где clusters приходит из
// мутатора. Если clusters_from_image не разобрал строку, структура нулевая,
// а указатель на неё может быть и NULL — без проверки это разыменование
// NULL в page_header_size, что давало SIGSEGV на unlink после putContent.
int raidkon_ufsr_clusters_dir_type_bytes(const raidkon_ufsr_clusters_t *c)
{
	if (!c) {
		return 0;
	}

	return (c->dun_bits + 7) / 8;
}

int raidkon_ufsr_clusters_file_type_bytes(const raidkon_ufsr_clusters_t *c)
{
	if (!c) {
		return 0;
	}

	return (c->fun_bits + 7) / 8;
}

int raidkon_ufsr_clusters_page_size_bytes(const raidkon_ufsr_clusters_t *c, int page_type, int cluster_type)
{
	if (!c) {
		return 0;
	}
	int *sizes = c->file_sizes_kib;
	int count = c->file_count;

	if (page_type == RAIDKON_UFSR_PAGE_TYPE_DIR) {
		sizes = c->dir_sizes_kib;
		count = c->dir_count;
	}
	if (cluster_type < 0 || cluster_type >= count) {
		raidkon_ufsr_throw_runtime("invalid cluster_type");

		return 0;
	}

	return sizes[cluster_type] * 1024;
}

static int raidkon_ufsr_pick_cluster(int *sizes_kib, int count, int need_bytes)
{
	int i;

	for (i = 0; i < count; i++) {
		if (sizes_kib[i] * 1024 >= need_bytes) {
			return i;
		}
	}
	if (count <= 0) {
		raidkon_ufsr_throw_runtime("empty cluster list");

		return 0;
	}

	return count - 1;
}

int raidkon_ufsr_clusters_pick_dir_cluster(const raidkon_ufsr_clusters_t *c, int need_content_bytes, int header_bytes)
{
	return raidkon_ufsr_pick_cluster(c->dir_sizes_kib, c->dir_count, need_content_bytes + header_bytes);
}

int raidkon_ufsr_clusters_pick_file_cluster(const raidkon_ufsr_clusters_t *c, int payload_bytes, int header_bytes)
{
	return raidkon_ufsr_pick_cluster(c->file_sizes_kib, c->file_count, payload_bytes + header_bytes);
}

bool raidkon_ufsr_superblock_read(raidkon_ufsr_image_object *img, raidkon_ufsr_superblock_t *out)
{
	zend_string *bytes;

	bytes = raidkon_ufsr_image_read(img, 0, RAIDKON_UFSR_SUPERBLOCK_SIZE);
	if (ZSTR_LEN(bytes) != RAIDKON_UFSR_SUPERBLOCK_SIZE
		|| memcmp(ZSTR_VAL(bytes), RAIDKON_UFSR_MAGIC, 4) != 0) {
		zend_string_release(bytes);
		raidkon_ufsr_throw_runtime("invalid UFSR superblock");

		return 0;
	}
	if (raidkon_ufsr_wire_u32le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 4) != RAIDKON_UFSR_FORMAT_VERSION) {
		zend_string_release(bytes);
		raidkon_ufsr_throw_runtime("unsupported UFSR format version");

		return 0;
	}
	out->root_page_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 8);
	out->index_page_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 16);
	out->clusters_length = raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 24);
	out->free_dirs_cluster_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 32);
	out->free_files_cluster_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 40);
	out->size = raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), 48);
	zend_string_release(bytes);

	return 1;
}

bool raidkon_ufsr_superblock_write(raidkon_ufsr_image_object *img, const raidkon_ufsr_superblock_t *sb)
{
	zend_string *part;
	smart_str bytes = {0};

	smart_str_appendl(&bytes, RAIDKON_UFSR_MAGIC, 4);
	part = raidkon_ufsr_wire_pack_u32le(RAIDKON_UFSR_FORMAT_VERSION);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(sb->root_page_offset);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(sb->index_page_offset);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(sb->clusters_length);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(sb->free_dirs_cluster_offset);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(sb->free_files_cluster_offset);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(sb->size);
	smart_str_appendl(&bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	smart_str_0(&bytes);

	if (!raidkon_ufsr_image_write(img, 0, ZSTR_VAL(bytes.s), ZSTR_LEN(bytes.s))) {
		smart_str_free(&bytes);

		return 0;
	}
	smart_str_free(&bytes);

	return 1;
}

uint64_t raidkon_ufsr_superblock_data_region_start(const raidkon_ufsr_superblock_t *sb)
{
	return RAIDKON_UFSR_CLUSTERS_OFFSET + sb->clusters_length + (2 * RAIDKON_UFSR_FREE_LIST_REGION_SIZE);
}

zend_string *raidkon_ufsr_internal_path_norm(zend_string *path)
{
	const char *p = ZSTR_VAL(path);
	size_t len = ZSTR_LEN(path);
	smart_str out = {0};
	const char *seg_start;
	bool first = 1;

	if (len == 0 || (len == 1 && p[0] == '.')) {
		return ZSTR_EMPTY_ALLOC();
	}
	seg_start = p;
	for (size_t i = 0; i <= len; i++) {
		if (i < len && p[i] != '/') {
			continue;
		}
		size_t seg_len = (size_t) (p + i - seg_start);
		if (seg_len == 0 || (seg_len == 1 && seg_start[0] == '.')) {
			seg_start = p + i + 1;
			continue;
		}
		if (seg_len == 2 && seg_start[0] == '.' && seg_start[1] == '.') {
			/* pop last segment; ведущий ".." при пустом буфере просто отбрасывается */
			if (out.s) {
				size_t cur = ZSTR_LEN(out.s);

				while (cur > 0 && ZSTR_VAL(out.s)[cur - 1] != '/') {
					cur--;
				}
				if (cur > 0) {
					out.s = zend_string_realloc(out.s, cur, 0);
					ZSTR_LEN(out.s) = cur;
				} else {
					zend_string_release(out.s);
					out.s = NULL;
					first = 1;
				}
			}
			seg_start = p + i + 1;
			continue;
		}
		if (!first) {
			smart_str_appendc(&out, '/');
		}
		smart_str_appendl(&out, seg_start, seg_len);
		first = 0;
		seg_start = p + i + 1;
	}
	smart_str_0(&out);

	return out.s ? out.s : ZSTR_EMPTY_ALLOC();
}

zend_string *raidkon_ufsr_internal_path_from_path(zend_string *mount_path, zend_string *path)
{
	/* Эталон: InternalPath::fromPath() — нормализуем путь и переводим
	 * в internal-вид относительно mount. Путь вне mount → NULL. */
	zend_string *norm = raidkon_ufsr_internal_path_norm(path);
	zend_string *out;

	if (ZSTR_LEN(norm) == 0) {
		zend_string_release(norm);

		return NULL;
	}
	out = raidkon_ufsr_internal_path_to_internal(mount_path, norm);
	zend_string_release(norm);

	return out;
}

void raidkon_ufsr_internal_path_segments(zend_string *path, zval *return_value)
{
	/* Эталон: InternalPath::segments() — список непустых сегментов,
	 * без разрешения "." и ".." (это делает norm()). */
	const char *p = ZSTR_VAL(path);
	size_t len = ZSTR_LEN(path);
	size_t start = 0;
	size_t i;

	array_init(return_value);
	for (i = 0; i <= len; i++) {
		if (i < len && p[i] != '/') {
			continue;
		}
		if (i > start) {
			add_next_index_stringl(return_value, p + start, i - start);
		}
		start = i + 1;
	}
}

zend_string *raidkon_ufsr_internal_path_to_internal(zend_string *mount_path, zend_string *canonical_path)
{
	size_t mount_len = ZSTR_LEN(mount_path);
	const char *mount = ZSTR_VAL(mount_path);
	const char *canon = ZSTR_VAL(canonical_path);
	size_t canon_len = ZSTR_LEN(canonical_path);

	while (mount_len > 0 && mount[mount_len - 1] == '/') {
		mount_len--;
	}
	if (canon_len == mount_len && strncmp(canon, mount, mount_len) == 0) {
		return ZSTR_EMPTY_ALLOC();
	}
	if (mount_len + 1 > canon_len || canon[mount_len] != '/') {
		return NULL;
	}
	if (strncmp(canon, mount, mount_len) != 0) {
		return NULL;
	}

	return raidkon_ufsr_internal_path_norm(zend_string_init(canon + mount_len + 1, canon_len - mount_len - 1, 0));
}

zend_string *raidkon_ufsr_internal_path_from_internal(zend_string *mount_path, zend_string *internal)
{
	size_t mount_len = ZSTR_LEN(mount_path);
	smart_str out = {0};

	while (mount_len > 0 && ZSTR_VAL(mount_path)[mount_len - 1] == '/') {
		mount_len--;
	}
	smart_str_appendl(&out, ZSTR_VAL(mount_path), mount_len);
	if (ZSTR_LEN(internal) > 0) {
		smart_str_appendc(&out, '/');
		smart_str_appendl(&out, ZSTR_VAL(internal), ZSTR_LEN(internal));
	}
	smart_str_0(&out);

	return out.s;
}

zend_string *raidkon_ufsr_internal_path_dirname(zend_string *internal)
{
	const char *p = ZSTR_VAL(internal);
	size_t len = ZSTR_LEN(internal);
	size_t pos = 0;

	if (len == 0) {
		return ZSTR_EMPTY_ALLOC();
	}
	for (size_t i = len; i > 0; i--) {
		if (p[i - 1] == '/') {
			pos = i - 1;
			break;
		}
	}
	if (pos == 0 && p[0] != '/') {
		return ZSTR_EMPTY_ALLOC();
	}

	return zend_string_init(p, pos, 0);
}

zend_string *raidkon_ufsr_internal_path_basename(zend_string *internal)
{
	const char *p = ZSTR_VAL(internal);
	size_t len = ZSTR_LEN(internal);
	size_t start = 0;

	if (len == 0) {
		return ZSTR_EMPTY_ALLOC();
	}
	for (size_t i = len; i > 0; i--) {
		if (p[i - 1] == '/') {
			start = i;
			break;
		}
	}

	return zend_string_init(p + start, len - start, 0);
}

zend_string *raidkon_ufsr_internal_path_join(zend_string *parent, zend_string *name)
{
	if (ZSTR_LEN(parent) == 0) {
		return zend_string_copy(name);
	}
	zend_string *out = zend_string_alloc(ZSTR_LEN(parent) + 1 + ZSTR_LEN(name), 0);
	memcpy(ZSTR_VAL(out), ZSTR_VAL(parent), ZSTR_LEN(parent));
	ZSTR_VAL(out)[ZSTR_LEN(parent)] = '/';
	memcpy(ZSTR_VAL(out) + ZSTR_LEN(parent) + 1, ZSTR_VAL(name), ZSTR_LEN(name));
	ZSTR_VAL(out)[ZSTR_LEN(out)] = '\0';

	return out;
}

int raidkon_ufsr_internal_path_depth(zend_string *internal)
{
	if (ZSTR_LEN(internal) == 0) {
		return 0;
	}
	int depth = 1;
	for (size_t i = 0; i < ZSTR_LEN(internal); i++) {
		if (ZSTR_VAL(internal)[i] == '/') {
			depth++;
		}
	}

	return depth;
}

uint64_t raidkon_ufsr_path_hash(zend_string *internal_path, uint64_t seed)
{
	zval func, algo, data, options, seed_key, seed_val, binary, ret;
	zval args[4];
	zend_string *hex;
	uint64_t hash = 0;
	int i;

	ZVAL_STRING(&func, "hash");
	ZVAL_STRING(&algo, "xxh3");
	ZVAL_STR_COPY(&data, internal_path);
	array_init(&options);
	ZVAL_STRING(&seed_key, "seed");
	ZVAL_LONG(&seed_val, (zend_long) seed);
	zend_hash_update(Z_ARRVAL(options), Z_STR(seed_key), &seed_val);
	ZVAL_FALSE(&binary);
	ZVAL_COPY(&args[0], &algo);
	ZVAL_COPY(&args[1], &data);
	ZVAL_COPY(&args[2], &binary);
	ZVAL_COPY(&args[3], &options);
	if (call_user_function(CG(function_table), NULL, &func, &ret, 4, args) != SUCCESS || Z_TYPE(ret) != IS_STRING) {
		zval_ptr_dtor(&func);
		zval_ptr_dtor(&algo);
		zval_ptr_dtor(&data);
		zval_ptr_dtor(&options);
		zval_ptr_dtor(&ret);

		return 0;
	}
	hex = Z_STR(ret);
	for (i = 0; i < 15 && i < ZSTR_LEN(hex); i++) {
		char c = ZSTR_VAL(hex)[i];
		int digit = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : 0;
		hash = (hash << 4) | (uint64_t) digit;
	}
	zval_ptr_dtor(&func);
	zval_ptr_dtor(&algo);
	zval_ptr_dtor(&data);
	zval_ptr_dtor(&options);
	zval_ptr_dtor(&ret);

	return hash;
}

int raidkon_ufsr_page_header_size(int page_type, const raidkon_ufsr_clusters_t *clusters, bool continuation)
{
	if (continuation) {
		return 17;
	}
	int type_bytes = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);

	return 1 + type_bytes + 8;
}

// raidkon_ufsr_page_read_depth — page_read с защитой от циклов цепочки.
//
// Continuation-страница хранит chain_start, и обычный разбор идёт рекурсией:
// цепочка «хвост → начало». В корректном образе глубина равна 1 — начало
// цепочки не continuation. В повреждённом (или записанном другим кодом)
// образе chain_start может указывать на continuation снова, и рекурсия
// уходит в бесконечность: стек кончается, PHP падает с SIGSEGV в getContent.
//
// Поэтому глубина ограничена, а повторное смещение в текущей цепочке —
// ошибка чтения, а не повод рекурсировать дальше.
#define RAIDKON_UFSR_PAGE_CHAIN_MAX_DEPTH 8

static bool raidkon_ufsr_page_read_depth(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t page_offset,
	int chain_page_type,
	int chain_cluster_type,
	raidkon_ufsr_page_view_t *out,
	int depth,
	uint64_t *seen,
	int seen_count
);

bool raidkon_ufsr_page_read(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t page_offset,
	int chain_page_type,
	int chain_cluster_type,
	raidkon_ufsr_page_view_t *out
)
{
	uint64_t seen[RAIDKON_UFSR_PAGE_CHAIN_MAX_DEPTH];

	return raidkon_ufsr_page_read_depth(
		img, clusters, page_offset, chain_page_type, chain_cluster_type, out, 0, seen, 0
	);
}

static bool raidkon_ufsr_page_read_depth(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t page_offset,
	int chain_page_type,
	int chain_cluster_type,
	raidkon_ufsr_page_view_t *out,
	int depth,
	uint64_t *seen,
	int seen_count
)
{
	if (depth >= RAIDKON_UFSR_PAGE_CHAIN_MAX_DEPTH) {
		return 0;
	}
	for (int i = 0; i < seen_count; i++) {
		if (seen[i] == page_offset) {
			return 0;
		}
	}
	seen[seen_count++] = page_offset;
	zend_string *flags_bytes;
	uint8_t flags;

	flags_bytes = raidkon_ufsr_image_read(img, (int) page_offset, 1);
	if (ZSTR_LEN(flags_bytes) < 1) {
		zend_string_release(flags_bytes);

		return 0;
	}
	flags = (uint8_t) ZSTR_VAL(flags_bytes)[0];
	zend_string_release(flags_bytes);

	if ((flags >> 2) & 1) {
		zend_string *header = raidkon_ufsr_image_read(img, (int) page_offset, 17);
		uint64_t chain_start = raidkon_ufsr_wire_u64le(ZSTR_VAL(header), ZSTR_LEN(header), 1);
		uint64_t next_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(header), ZSTR_LEN(header), 9);
		raidkon_ufsr_page_view_t chain;

		zend_string_release(header);
		if (!raidkon_ufsr_page_read_depth(
			img, clusters, chain_start, chain_page_type, chain_cluster_type,
			&chain, depth + 1, seen, seen_count
		)) {
			return 0;
		}
		out->page_offset = (uint64_t) page_offset;
		out->page_type = chain.page_type;
		out->cluster_type = chain.cluster_type;
		out->page_size_bytes = chain.page_size_bytes;
		out->content_offset = (int) page_offset + 17;
		out->content_size = chain.page_size_bytes - 17;
		out->next_offset = next_offset;
		out->is_continuation = 1;
		out->chain_start_offset = chain_start;

		return 1;
	}

	int page_type = flags & 3;
	int type_bytes = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);
	int header_size = 1 + type_bytes + 8;
	zend_string *header = raidkon_ufsr_image_read(img, (int) page_offset, header_size);
	int cluster_type = raidkon_ufsr_wire_u_le(
		ZSTR_VAL(header), ZSTR_LEN(header), 1,
		page_type == RAIDKON_UFSR_PAGE_TYPE_DIR ? clusters->dun_bits : clusters->fun_bits
	);
	uint64_t next_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(header), ZSTR_LEN(header), 1 + type_bytes);
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);

	zend_string_release(header);
	// Короткое чтение заголовка или невалидный cluster_type дают page_size = 0.
	// Дальше content_size стал бы отрицательным, а вызывающий (buckets_write_all,
	// payload_read_range) работал бы с page_type из мусора и падал на NULL.
	// Страница без валидного размера — это ошибка чтения, а не пустая страница.
	if (page_size <= 0 || page_size <= header_size) {
		return 0;
	}
	out->page_offset = page_offset;
	out->page_type = page_type;
	out->cluster_type = cluster_type;
	out->page_size_bytes = page_size;
	out->content_offset = (int) page_offset + header_size;
	out->content_size = page_size - header_size;
	out->next_offset = next_offset;
	out->is_continuation = 0;
	out->chain_start_offset = page_offset;

	return 1;
}

zend_string *raidkon_ufsr_page_encode_first(
	int page_type, int cluster_type, const raidkon_ufsr_clusters_t *clusters,
	uint64_t next_offset, const char *content, size_t content_len
)
{
	int type_bytes = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	zend_string *header_part, *next_part, *type_part;
	smart_str page = {0};
	int pad_len;

	type_part = raidkon_ufsr_wire_pack_u(
		page_type == RAIDKON_UFSR_PAGE_TYPE_DIR ? clusters->dun_bits : clusters->fun_bits,
		cluster_type
	);
	next_part = raidkon_ufsr_wire_pack_u64le(next_offset);
	header_part = raidkon_ufsr_wire_pack_u8(page_type & 3);
	smart_str_appendl(&page, ZSTR_VAL(header_part), ZSTR_LEN(header_part));
	zend_string_release(header_part);
	smart_str_appendl(&page, ZSTR_VAL(type_part), ZSTR_LEN(type_part));
	zend_string_release(type_part);
	smart_str_appendl(&page, ZSTR_VAL(next_part), ZSTR_LEN(next_part));
	zend_string_release(next_part);
	smart_str_appendl(&page, content, content_len);
	pad_len = page_size - (int) ZSTR_LEN(page.s);
	if (pad_len < 0) {
		smart_str_free(&page);
		raidkon_ufsr_throw_runtime("page content exceeds cluster capacity");

		return NULL;
	}
	for (int i = 0; i < pad_len; i++) {
		smart_str_appendc(&page, '\0');
	}
	smart_str_0(&page);

	return page.s;
}

zend_string *raidkon_ufsr_page_encode_continuation(
	uint64_t chain_start, const raidkon_ufsr_clusters_t *clusters,
	int page_type, int cluster_type, uint64_t next_offset, const char *content, size_t content_len
)
{
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	zend_string *flag, *chain_part, *next_part;
	smart_str page = {0};
	int pad_len;

	flag = raidkon_ufsr_wire_pack_u8(4);
	chain_part = raidkon_ufsr_wire_pack_u64le(chain_start);
	next_part = raidkon_ufsr_wire_pack_u64le(next_offset);
	smart_str_appendl(&page, ZSTR_VAL(flag), ZSTR_LEN(flag));
	zend_string_release(flag);
	smart_str_appendl(&page, ZSTR_VAL(chain_part), ZSTR_LEN(chain_part));
	zend_string_release(chain_part);
	smart_str_appendl(&page, ZSTR_VAL(next_part), ZSTR_LEN(next_part));
	zend_string_release(next_part);
	smart_str_appendl(&page, content, content_len);
	pad_len = page_size - 17 - (int) content_len;
	for (int i = 0; i < pad_len; i++) {
		smart_str_appendc(&page, '\0');
	}
	smart_str_0(&page);

	return page.s;
}

void raidkon_ufsr_child_record_free(raidkon_ufsr_child_record_t *child)
{
	if (child && child->name) {
		zend_string_release(child->name);
		child->name = NULL;
	}
}

bool raidkon_ufsr_child_read(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	int offset, raidkon_ufsr_child_record_t *out
)
{
	zend_string *prefix, *full;
	uint8_t flags;
	int type;
	int type_bytes;
	int total_prefix;
	uint32_t name_size;
	const char *wire;

	prefix = raidkon_ufsr_image_read(img, offset, 37);
	if (ZSTR_LEN(prefix) < 37) {
		zend_string_release(prefix);

		return 0;
	}
	flags = (uint8_t) ZSTR_VAL(prefix)[0];
	type = flags & 3;
	out->deleted = ((flags >> 2) & 1) == 1;
	type_bytes = type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);
	total_prefix = RAIDKON_UFSR_CHILD_FIXED_SIZE + type_bytes;
	name_size = raidkon_ufsr_wire_u32le(ZSTR_VAL(prefix), ZSTR_LEN(prefix), 25);
	zend_string_release(prefix);
	if (name_size > 4096) {
		raidkon_ufsr_throw_runtime("invalid child name size");

		return 0;
	}
	full = raidkon_ufsr_image_read(img, offset, total_prefix + (int) name_size);
	if (ZSTR_LEN(full) < (size_t) total_prefix + name_size) {
		zend_string_release(full);

		return 0;
	}
	wire = ZSTR_VAL(full);
	out->offset = offset;
	out->type = type;
	out->create_at = raidkon_ufsr_wire_u32le(wire, ZSTR_LEN(full), 1);
	out->last_update_at = raidkon_ufsr_wire_u32le(wire, ZSTR_LEN(full), 5);
	out->atime = raidkon_ufsr_wire_u32le(wire, ZSTR_LEN(full), 9);
	out->ctime = raidkon_ufsr_wire_u32le(wire, ZSTR_LEN(full), 13);
	out->mode = raidkon_ufsr_wire_u32le(wire, ZSTR_LEN(full), 17);
	out->uid = raidkon_ufsr_wire_u16le(wire, ZSTR_LEN(full), 21);
	out->gid = raidkon_ufsr_wire_u16le(wire, ZSTR_LEN(full), 23);
	out->size = raidkon_ufsr_wire_u64le(wire, ZSTR_LEN(full), 29);
	out->cluster_type = raidkon_ufsr_wire_u_le(
		wire, ZSTR_LEN(full), 37,
		type == RAIDKON_UFSR_CHILD_TYPE_DIR ? clusters->dun_bits : clusters->fun_bits
	);
	out->pages = raidkon_ufsr_wire_u16le(wire, ZSTR_LEN(full), 37 + type_bytes);
	out->content_offset = raidkon_ufsr_wire_u64le(wire, ZSTR_LEN(full), 39 + type_bytes);
	out->name = zend_string_init(wire + total_prefix, name_size, 0);
	zend_string_release(full);

	return 1;
}

int raidkon_ufsr_child_size_bytes(const raidkon_ufsr_clusters_t *clusters, int type, zend_string *name)
{
	int type_bytes = type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);

	return RAIDKON_UFSR_CHILD_FIXED_SIZE + type_bytes + (int) ZSTR_LEN(name);
}

zend_string *raidkon_ufsr_child_encode(
	const raidkon_ufsr_clusters_t *clusters, int type, int mode, int uid, int gid,
	zend_string *name, uint64_t size, int cluster_type, int pages, uint64_t content_offset, int now
)
{
	int type_bytes = type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);
	int bits = type == RAIDKON_UFSR_CHILD_TYPE_DIR ? clusters->dun_bits : clusters->fun_bits;
	zend_string *parts[12];
	smart_str out = {0};
	int i;

	if (now <= 0) {
		now = (int) time(NULL);
	}
	parts[0] = raidkon_ufsr_wire_pack_u8(type & 3);
	parts[1] = raidkon_ufsr_wire_pack_u32le(now);
	parts[2] = raidkon_ufsr_wire_pack_u32le(now);
	parts[3] = raidkon_ufsr_wire_pack_u32le(now);
	parts[4] = raidkon_ufsr_wire_pack_u32le(now);
	parts[5] = raidkon_ufsr_wire_pack_u32le(mode);
	parts[6] = raidkon_ufsr_wire_pack_u16le(uid);
	parts[7] = raidkon_ufsr_wire_pack_u16le(gid);
	parts[8] = raidkon_ufsr_wire_pack_u32le((int) ZSTR_LEN(name));
	parts[9] = raidkon_ufsr_wire_pack_u64le(size);
	parts[10] = raidkon_ufsr_wire_pack_u(bits, cluster_type);
	parts[11] = raidkon_ufsr_wire_pack_u16le(pages);
	for (i = 0; i < 10; i++) {
		smart_str_appendl(&out, ZSTR_VAL(parts[i]), ZSTR_LEN(parts[i]));
		zend_string_release(parts[i]);
	}
	smart_str_appendl(&out, ZSTR_VAL(parts[10]), ZSTR_LEN(parts[10]));
	zend_string_release(parts[10]);
	smart_str_appendl(&out, ZSTR_VAL(parts[11]), ZSTR_LEN(parts[11]));
	zend_string_release(parts[11]);
	{
		zend_string *co = raidkon_ufsr_wire_pack_u64le(content_offset);
		smart_str_appendl(&out, ZSTR_VAL(co), ZSTR_LEN(co));
		zend_string_release(co);
	}
	smart_str_appendl(&out, ZSTR_VAL(name), ZSTR_LEN(name));
	smart_str_0(&out);

	return out.s;
}

zend_string *raidkon_ufsr_child_encode_state(
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_child_record_t *child,
	uint64_t size,
	int cluster_type,
	int pages,
	uint64_t content_offset
)
{
	int type_bytes = child->type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);
	int bits = child->type == RAIDKON_UFSR_CHILD_TYPE_DIR ? clusters->dun_bits : clusters->fun_bits;
	uint8_t flags = (uint8_t) ((child->type & 3) | (child->deleted ? 4 : 0));
	zend_string *parts[12];
	smart_str out = {0};
	int now = (int) time(NULL);
	int i;

	parts[0] = raidkon_ufsr_wire_pack_u8((int) flags);
	parts[1] = raidkon_ufsr_wire_pack_u32le((int) child->create_at);
	parts[2] = raidkon_ufsr_wire_pack_u32le(now);
	parts[3] = raidkon_ufsr_wire_pack_u32le((int) child->atime);
	parts[4] = raidkon_ufsr_wire_pack_u32le(now);
	parts[5] = raidkon_ufsr_wire_pack_u32le((int) child->mode);
	parts[6] = raidkon_ufsr_wire_pack_u16le(child->uid);
	parts[7] = raidkon_ufsr_wire_pack_u16le(child->gid);
	parts[8] = raidkon_ufsr_wire_pack_u32le((int) ZSTR_LEN(child->name));
	parts[9] = raidkon_ufsr_wire_pack_u64le(size);
	parts[10] = raidkon_ufsr_wire_pack_u(bits, cluster_type);
	parts[11] = raidkon_ufsr_wire_pack_u16le(pages);
	for (i = 0; i < 10; i++) {
		smart_str_appendl(&out, ZSTR_VAL(parts[i]), ZSTR_LEN(parts[i]));
		zend_string_release(parts[i]);
	}
	smart_str_appendl(&out, ZSTR_VAL(parts[10]), ZSTR_LEN(parts[10]));
	zend_string_release(parts[10]);
	smart_str_appendl(&out, ZSTR_VAL(parts[11]), ZSTR_LEN(parts[11]));
	zend_string_release(parts[11]);
	{
		zend_string *co = raidkon_ufsr_wire_pack_u64le(content_offset);

		smart_str_appendl(&out, ZSTR_VAL(co), ZSTR_LEN(co));
		zend_string_release(co);
	}
	smart_str_appendl(&out, ZSTR_VAL(child->name), ZSTR_LEN(child->name));
	smart_str_0(&out);
	(void) type_bytes;

	return out.s;
}

static zend_long raidkon_ufsr_zval_read_long(zval *obj, const char *name)
{
	zval rv;
	zval *prop = zend_read_property(Z_OBJCE_P(obj), Z_OBJ_P(obj), name, strlen(name), 1, &rv);

	return zval_get_long(prop);
}

bool raidkon_ufsr_zval_to_superblock(zval *zv, raidkon_ufsr_superblock_t *out)
{
	if (Z_TYPE_P(zv) != IS_OBJECT) {
		return 0;
	}
	out->root_page_offset = (uint64_t) raidkon_ufsr_zval_read_long(zv, "rootPageOffset");
	out->index_page_offset = (uint64_t) raidkon_ufsr_zval_read_long(zv, "indexPageOffset");
	out->clusters_length = (uint64_t) raidkon_ufsr_zval_read_long(zv, "clustersLength");
	out->free_dirs_cluster_offset = (uint64_t) raidkon_ufsr_zval_read_long(zv, "freeDirsClusterOffset");
	out->free_files_cluster_offset = (uint64_t) raidkon_ufsr_zval_read_long(zv, "freeFilesClusterOffset");
	out->size = (uint64_t) raidkon_ufsr_zval_read_long(zv, "size");

	return 1;
}

static bool raidkon_ufsr_zval_read_int_array(zval *obj, const char *name, int **out_sizes, int *out_count)
{
	zval rv;
	zval *prop = zend_read_property(Z_OBJCE_P(obj), Z_OBJ_P(obj), name, strlen(name), 1, &rv);
	HashTable *ht;
	int cap = 8;
	int n = 0;

	*out_sizes = ecalloc(cap, sizeof(int));
	*out_count = 0;
	if (Z_TYPE_P(prop) != IS_ARRAY) {
		return 0;
	}
	ht = Z_ARRVAL_P(prop);
	{
		zval *item;

		ZEND_HASH_FOREACH_VAL(ht, item) {
			if (n >= cap) {
				cap *= 2;
				*out_sizes = erealloc(*out_sizes, cap * sizeof(int));
			}
			(*out_sizes)[n++] = (int) zval_get_long(item);
		} ZEND_HASH_FOREACH_END();
	}
	*out_count = n;

	return n > 0;
}

bool raidkon_ufsr_zval_to_clusters(zval *zv, raidkon_ufsr_clusters_t *out)
{
	if (Z_TYPE_P(zv) != IS_OBJECT) {
		return 0;
	}
	memset(out, 0, sizeof(*out));
	if (!raidkon_ufsr_zval_read_int_array(zv, "dirSizesKib", &out->dir_sizes_kib, &out->dir_count)) {
		return 0;
	}
	if (!raidkon_ufsr_zval_read_int_array(zv, "fileSizesKib", &out->file_sizes_kib, &out->file_count)) {
		raidkon_ufsr_clusters_free(out);

		return 0;
	}
	out->dun_bits = raidkon_ufsr_bits_for_count(out->dir_count);
	out->fun_bits = raidkon_ufsr_bits_for_count(out->file_count);

	return 1;
}

zval *raidkon_ufsr_clusters_to_zval(const raidkon_ufsr_clusters_t *clusters, zval *out)
{
	zval dir_arr, file_arr;
	int i;

	array_init(&dir_arr);
	for (i = 0; i < clusters->dir_count; i++) {
		add_next_index_long(&dir_arr, clusters->dir_sizes_kib[i]);
	}
	array_init(&file_arr);
	for (i = 0; i < clusters->file_count; i++) {
		add_next_index_long(&file_arr, clusters->file_sizes_kib[i]);
	}
	object_init_ex(out, raidkon_ufsr_clusters_ce);
	zend_update_property(
		raidkon_ufsr_clusters_ce, Z_OBJ_P(out), "dirSizesKib", sizeof("dirSizesKib") - 1, &dir_arr
	);
	zend_update_property(
		raidkon_ufsr_clusters_ce, Z_OBJ_P(out), "fileSizesKib", sizeof("fileSizesKib") - 1, &file_arr
	);
	zend_update_property_long(
		raidkon_ufsr_clusters_ce, Z_OBJ_P(out), "dunBits", sizeof("dunBits") - 1, clusters->dun_bits
	);
	zend_update_property_long(
		raidkon_ufsr_clusters_ce, Z_OBJ_P(out), "funBits", sizeof("funBits") - 1, clusters->fun_bits
	);
	zval_ptr_dtor(&dir_arr);
	zval_ptr_dtor(&file_arr);

	return out;
}

zval *raidkon_ufsr_superblock_to_zval(const raidkon_ufsr_superblock_t *sb, zval *out)
{
	object_init_ex(out, raidkon_ufsr_superblock_ce);
	zend_update_property_long(raidkon_ufsr_superblock_ce, Z_OBJ_P(out), "rootPageOffset", sizeof("rootPageOffset") - 1, (zend_long) sb->root_page_offset);
	zend_update_property_long(raidkon_ufsr_superblock_ce, Z_OBJ_P(out), "indexPageOffset", sizeof("indexPageOffset") - 1, (zend_long) sb->index_page_offset);
	zend_update_property_long(raidkon_ufsr_superblock_ce, Z_OBJ_P(out), "clustersLength", sizeof("clustersLength") - 1, (zend_long) sb->clusters_length);
	zend_update_property_long(raidkon_ufsr_superblock_ce, Z_OBJ_P(out), "freeDirsClusterOffset", sizeof("freeDirsClusterOffset") - 1, (zend_long) sb->free_dirs_cluster_offset);
	zend_update_property_long(raidkon_ufsr_superblock_ce, Z_OBJ_P(out), "freeFilesClusterOffset", sizeof("freeFilesClusterOffset") - 1, (zend_long) sb->free_files_cluster_offset);
	zend_update_property_long(raidkon_ufsr_superblock_ce, Z_OBJ_P(out), "size", sizeof("size") - 1, (zend_long) sb->size);

	return out;
}

void raidkon_ufsr_register_format_classes(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Superblock", NULL);
	raidkon_ufsr_superblock_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "rootPageOffset", sizeof("rootPageOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "indexPageOffset", sizeof("indexPageOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "clustersLength", sizeof("clustersLength") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "freeDirsClusterOffset", sizeof("freeDirsClusterOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "freeFilesClusterOffset", sizeof("freeFilesClusterOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "size", sizeof("size") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ClustersBlock", NULL);
	raidkon_ufsr_clusters_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "dirSizesKib", sizeof("dirSizesKib") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "fileSizesKib", sizeof("fileSizesKib") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "dunBits", sizeof("dunBits") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "funBits", sizeof("funBits") - 1, ZEND_ACC_PUBLIC);
}
