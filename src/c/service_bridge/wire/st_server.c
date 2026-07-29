#include "st_server.h"
#include "st_msgpack.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <poll.h>
#include <stddef.h>
#include <errno.h>

#define ST_OP_CONN_HELLO "conn.hello"
#define ST_OP_CONN_HELLO_ACK "conn.hello.ack"
#define ST_OP_MESSAGE_SEND "message.send"
#define ST_OP_MESSAGE_SEND_ACK "message.send.ack"
#define ST_OP_CALL_INVOKE "call.invoke"
#define ST_OP_CALL_RESOLVE "call.resolve"
#define ST_OP_CALL_REJECT "call.reject"
#define ST_OP_CALL_CANCEL "call.cancel"
#define ST_OP_PING "ping"
#define ST_OP_PONG "pong"

typedef struct st_peer {
	int fd;
	char conn_id[64];
	char role[16];
	struct st_peer *next;
} st_peer_t;

struct st_server {
	zend_string *path;
	int listen_fd;
	uint64_t conn_seq;
	st_peer_t *peers;
	zend_bool closed;
};

static int write_env_fd(int fd, const char *op, const char *conn, uint64_t req, zval *body);
static int read_env_fd(int fd, char *op_out, size_t op_cap, char *conn_out, size_t conn_cap,
	uint64_t *req_out, zval *body_out, int timeout_ms);

static int write_env_fd(int fd, const char *op, const char *conn, uint64_t req, zval *body)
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

static int read_env_fd(int fd, char *op_out, size_t op_cap, char *conn_out, size_t conn_cap,
	uint64_t *req_out, zval *body_out, int timeout_ms)
{
	for (;;) {
		if (timeout_ms > 0) {
			struct pollfd pfd = { .fd = fd, .events = POLLIN };
			if (poll(&pfd, 1, timeout_ms) <= 0) {
				return FAILURE;
			}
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
		if (st_mp_unpack_env(raw, raw_len, NULL, op_out, op_cap, conn_out, conn_cap, req_out, body_out) == FAILURE) {
			free(raw);
			return FAILURE;
		}
		free(raw);
		return SUCCESS;
	}
}

static void peer_free(st_server_t *s, st_peer_t *peer)
{
	st_peer_t **pp = &s->peers;
	while (*pp) {
		if (*pp == peer) {
			*pp = peer->next;
			break;
		}
		pp = &(*pp)->next;
	}
	if (peer->fd >= 0) {
		close(peer->fd);
	}
	efree(peer);
}

static int peer_handshake(st_server_t *s, int cfd, st_peer_t *peer)
{
	char op[64];
	uint64_t req = 0;
	zval body;
	if (read_env_fd(cfd, op, sizeof(op), peer->conn_id, sizeof(peer->conn_id), &req, &body, 5000) == FAILURE) {
		return FAILURE;
	}
	if (strcmp(op, ST_OP_CONN_HELLO) != 0) {
		zval_ptr_dtor(&body);
		return FAILURE;
	}
	zval *role_zv = zend_hash_str_find(Z_ARRVAL(body), "role", 4);
	if (!role_zv || Z_TYPE_P(role_zv) != IS_STRING) {
		zval_ptr_dtor(&body);
		return FAILURE;
	}
	strncpy(peer->role, Z_STRVAL_P(role_zv), sizeof(peer->role) - 1);
	zval_ptr_dtor(&body);

	s->conn_seq++;
	snprintf(peer->conn_id, sizeof(peer->conn_id), "c%llu", (unsigned long long)s->conn_seq);

	zval ack;
	array_init(&ack);
	add_assoc_string(&ack, "conn_id", peer->conn_id);
	if (write_env_fd(cfd, ST_OP_CONN_HELLO_ACK, peer->conn_id, 0, &ack) == FAILURE) {
		zval_ptr_dtor(&ack);
		return FAILURE;
	}
	zval_ptr_dtor(&ack);
	return SUCCESS;
}

st_server_t *st_server_open(const char *path)
{
	st_server_t *s = ecalloc(1, sizeof(st_server_t));
	s->listen_fd = -1;
	s->path = zend_string_init(path, strlen(path), 0);
	(void)unlink(ZSTR_VAL(s->path));

	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) {
		st_server_close(s);
		return NULL;
	}
	struct sockaddr_un sa;
	memset(&sa, 0, sizeof(sa));
	sa.sun_family = AF_UNIX;
	memcpy(sa.sun_path, path, strlen(path) + 1);
	socklen_t salen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + strlen(path) + 1);
	if (bind(fd, (struct sockaddr *)&sa, salen) != 0) {
		close(fd);
		st_server_close(s);
		return NULL;
	}
	chmod(path, 0660);
	if (listen(fd, 32) != 0) {
		close(fd);
		st_server_close(s);
		return NULL;
	}
	s->listen_fd = fd;
	return s;
}

void st_server_close(st_server_t *s)
{
	if (!s) {
		return;
	}
	s->closed = 1;
	while (s->peers) {
		peer_free(s, s->peers);
	}
	if (s->listen_fd >= 0) {
		close(s->listen_fd);
		s->listen_fd = -1;
	}
	if (s->path) {
		(void)unlink(ZSTR_VAL(s->path));
		zend_string_release(s->path);
		s->path = NULL;
	}
	efree(s);
}

static st_peer_t *peer_by_fd(st_server_t *s, int peer_fd)
{
	for (st_peer_t *p = s->peers; p; p = p->next) {
		if (p->fd == peer_fd) {
			return p;
		}
	}
	return NULL;
}

int st_server_resolve(st_server_t *s, int peer_fd, uint64_t req, zval *data)
{
	st_peer_t *p = peer_by_fd(s, peer_fd);
	if (!p) {
		return FAILURE;
	}
	return write_env_fd(peer_fd, ST_OP_CALL_RESOLVE, p->conn_id, req, data);
}

int st_server_reject(st_server_t *s, int peer_fd, uint64_t req, const char *code, const char *message)
{
	st_peer_t *p = peer_by_fd(s, peer_fd);
	if (!p) {
		return FAILURE;
	}
	zval body;
	array_init(&body);
	add_assoc_string(&body, "code", (char *)code);
	add_assoc_string(&body, "message", (char *)message);
	int r = write_env_fd(peer_fd, ST_OP_CALL_REJECT, p->conn_id, req, &body);
	zval_ptr_dtor(&body);
	return r;
}

void st_server_event_free(st_server_event_t *ev)
{
	if (!ev) {
		return;
	}
	zval_ptr_dtor(&ev->data);
	memset(ev, 0, sizeof(*ev));
}

int st_server_poll(st_server_t *s, st_server_event_t *out, int timeout_ms)
{
	if (!s || s->closed) {
		return FAILURE;
	}

	struct pollfd pfds[64];
	int nfds = 0;
	pfds[nfds].fd = s->listen_fd;
	pfds[nfds].events = POLLIN;
	nfds++;

	for (st_peer_t *p = s->peers; p && nfds < 64; p = p->next) {
		pfds[nfds].fd = p->fd;
		pfds[nfds].events = POLLIN;
		nfds++;
	}

	if (poll(pfds, nfds, timeout_ms) <= 0) {
		return FAILURE;
	}

	if (pfds[0].revents & POLLIN) {
		int cfd = accept(s->listen_fd, NULL, NULL);
		if (cfd >= 0) {
			st_peer_t *peer = ecalloc(1, sizeof(st_peer_t));
			peer->fd = cfd;
			if (peer_handshake(s, cfd, peer) == SUCCESS) {
				peer->next = s->peers;
				s->peers = peer;
			} else {
				close(cfd);
				efree(peer);
			}
		}
	}

	for (st_peer_t *p = s->peers; p; p = p->next) {
		zend_bool ready = 0;
		for (int i = 1; i < nfds; i++) {
			if (pfds[i].fd == p->fd && (pfds[i].revents & POLLIN)) {
				ready = 1;
				break;
			}
		}
		if (!ready) {
			continue;
		}

		char op[64] = {0};
		uint64_t req = 0;
		zval body;
		if (read_env_fd(p->fd, op, sizeof(op), p->conn_id, sizeof(p->conn_id), &req, &body, 0) == FAILURE) {
			peer_free(s, p);
			out->kind = ST_EV_CLOSED;
			return SUCCESS;
		}

		if (strcmp(op, ST_OP_MESSAGE_SEND) == 0) {
			write_env_fd(p->fd, ST_OP_MESSAGE_SEND_ACK, p->conn_id, req, NULL);
			memset(out, 0, sizeof(*out));
			out->kind = ST_EV_MESSAGE;
			strncpy(out->conn_id, p->conn_id, sizeof(out->conn_id) - 1);
			out->peer_fd = p->fd;
			ZVAL_COPY_VALUE(&out->data, &body);
			return SUCCESS;
		}
		if (strcmp(op, ST_OP_CALL_INVOKE) == 0) {
			memset(out, 0, sizeof(*out));
			out->kind = ST_EV_CALL;
			strncpy(out->conn_id, p->conn_id, sizeof(out->conn_id) - 1);
			out->peer_fd = p->fd;
			out->req = req;
			ZVAL_COPY_VALUE(&out->data, &body);
			return SUCCESS;
		}
		if (strcmp(op, ST_OP_PING) == 0) {
			write_env_fd(p->fd, ST_OP_PONG, p->conn_id, req, NULL);
			zval_ptr_dtor(&body);
			continue;
		}
		zval_ptr_dtor(&body);
	}
	return FAILURE;
}
