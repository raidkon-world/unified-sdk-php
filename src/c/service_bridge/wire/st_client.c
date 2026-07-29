#include "st_client.h"
#include "st_msgpack.h"
#include "ext/standard/php_string.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <poll.h>
#include <stddef.h>

#define ST_OP_CONN_HELLO "conn.hello"
#define ST_OP_CONN_HELLO_ACK "conn.hello.ack"
#define ST_OP_MESSAGE_SEND "message.send"
#define ST_OP_MESSAGE_SEND_ACK "message.send.ack"
#define ST_OP_CALL_INVOKE "call.invoke"
#define ST_OP_CALL_CANCEL "call.cancel"
#define ST_OP_CALL_RESOLVE "call.resolve"
#define ST_OP_CALL_REJECT "call.reject"

static int read_env_blocking(int fd, const char *expect_op, char *op_out, size_t op_cap,
	char *conn_out, size_t conn_cap, uint64_t *req_out, zval *body_out, int timeout_ms)
{
	for (;;) {
		if (timeout_ms > 0) {
			struct pollfd pfd = { .fd = fd, .events = POLLIN };
			if (poll(&pfd, 1, timeout_ms) <= 0) return FAILURE;
		}
		uint8_t ft;
		uint8_t *raw = NULL;
		size_t raw_len = 0;
		if (st_frame_read(fd, &ft, &raw, &raw_len) == FAILURE) {
			free(raw);
			return FAILURE;
		}
		if (ft != ST_FRAME_CTRL) {
			free(raw);
			continue;
		}
		if (st_mp_unpack_env(raw, raw_len, expect_op, op_out, op_cap, conn_out, conn_cap, req_out, body_out) == FAILURE) {
			free(raw);
			return FAILURE;
		}
		free(raw);
		return SUCCESS;
	}
}

static int write_env(int fd, const char *op, const char *conn, uint64_t req, zval *body)
{
	uint32_t next_id = 0;
	zval local;
	if (body && Z_TYPE_P(body) == IS_ARRAY) {
		ZVAL_ARR(&local, zend_array_dup(Z_ARRVAL_P(body)));
	} else {
		array_init(&local);
	}
	if (st_send_blobs_for_array(fd, &local, &next_id) == FAILURE) {
		zval_ptr_dtor(&local);
		return FAILURE;
	}
	uint8_t *packed = NULL;
	size_t packed_len = 0;
	if (st_mp_pack_env(op, conn, req, &local, &packed, &packed_len) == FAILURE) {
		zval_ptr_dtor(&local);
		return FAILURE;
	}
	zval_ptr_dtor(&local);
	int r = st_frame_write(fd, ST_FRAME_CTRL, packed, packed_len);
	free(packed);
	return r;
}

static int dial(st_client_t *c)
{
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return FAILURE;
	struct sockaddr_un sa;
	memset(&sa, 0, sizeof(sa));
	sa.sun_family = AF_UNIX;
	const char *path = ZSTR_VAL(c->socket_path);
	if (strlen(path) >= sizeof(sa.sun_path)) {
		close(fd);
		return FAILURE;
	}
	memcpy(sa.sun_path, path, strlen(path) + 1);
	socklen_t salen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + strlen(path) + 1);
	if (connect(fd, (struct sockaddr *)&sa, salen) != 0) {
		close(fd);
		return FAILURE;
	}
	c->fd = fd;
	return SUCCESS;
}

int st_client_open(st_client_t *c, const char *path)
{
	memset(c, 0, sizeof(*c));
	c->fd = -1;
	c->socket_path = zend_string_init(path, strlen(path), 0);
	strncpy(c->role, "client", sizeof(c->role) - 1);
	if (dial(c) == FAILURE) {
		zend_string_release(c->socket_path);
		return FAILURE;
	}
	zval hello_body;
	array_init(&hello_body);
	add_assoc_string(&hello_body, "role", "client");
	if (write_env(c->fd, ST_OP_CONN_HELLO, "", 0, &hello_body) == FAILURE) {
		zval_ptr_dtor(&hello_body);
		st_client_close(c);
		return FAILURE;
	}
	zval_ptr_dtor(&hello_body);

	zval ack_body;
	uint64_t req = 0;
	char opbuf[64];
	if (read_env_blocking(c->fd, NULL, opbuf, sizeof(opbuf), c->conn_id, sizeof(c->conn_id), &req, &ack_body, 0) == FAILURE) {
		php_error_docref(NULL, E_WARNING, "socket_bridge: conn.hello.ack read failed");
		st_client_close(c);
		return FAILURE;
	}
	zval *cid = zend_hash_str_find(Z_ARRVAL(ack_body), "conn_id", 7);
	if (cid && Z_TYPE_P(cid) == IS_STRING) {
		strncpy(c->conn_id, Z_STRVAL_P(cid), sizeof(c->conn_id) - 1);
	}
	if (strcmp(opbuf, ST_OP_CONN_HELLO_ACK) != 0) {
		php_error_docref(NULL, E_WARNING, "socket_bridge: expected %s, got %s", ST_OP_CONN_HELLO_ACK, opbuf);
		zval_ptr_dtor(&ack_body);
		st_client_close(c);
		return FAILURE;
	}
	zval_ptr_dtor(&ack_body);
	return SUCCESS;
}

void st_client_close(st_client_t *c)
{
	if (c->fd >= 0) {
		close(c->fd);
		c->fd = -1;
	}
	if (c->socket_path) {
		zend_string_release(c->socket_path);
		c->socket_path = NULL;
	}
}

int st_client_send_sync(st_client_t *c, zval *data)
{
	c->next_req++;
	uint64_t req = c->next_req;
	if (write_env(c->fd, ST_OP_MESSAGE_SEND, c->conn_id, req, data) == FAILURE) {
		return FAILURE;
	}
	zval body;
	uint64_t got_req = 0;
	char opbuf[64];
	if (read_env_blocking(c->fd, ST_OP_MESSAGE_SEND_ACK, opbuf, sizeof(opbuf), c->conn_id, sizeof(c->conn_id), &got_req, &body, 0) == FAILURE) {
		return FAILURE;
	}
	zval_ptr_dtor(&body);
	return SUCCESS;
}

int st_client_call_sync(st_client_t *c, zval *data, zval *result_out, int timeout_ms)
{
	c->next_req++;
	uint64_t req = c->next_req;
	if (write_env(c->fd, ST_OP_CALL_INVOKE, c->conn_id, req, data) == FAILURE) {
		return FAILURE;
	}
	for (;;) {
		char conn[64] = {0};
		char op[64] = {0};
		uint64_t got_req = 0;
		zval body;
		if (read_env_blocking(c->fd, NULL, op, sizeof(op), conn, sizeof(conn), &got_req, &body, timeout_ms) == FAILURE) {
			write_env(c->fd, ST_OP_CALL_CANCEL, c->conn_id, req, NULL);
			return FAILURE;
		}
		if (got_req != req) {
			zval_ptr_dtor(&body);
			continue;
		}
		if (strcmp(op, ST_OP_CALL_REJECT) == 0) {
			zval_ptr_dtor(&body);
			return FAILURE;
		}
		if (strcmp(op, ST_OP_CALL_RESOLVE) != 0) {
			zval_ptr_dtor(&body);
			continue;
		}
		ZVAL_COPY(result_out, &body);
		zval_ptr_dtor(&body);
		return SUCCESS;
	}
}
