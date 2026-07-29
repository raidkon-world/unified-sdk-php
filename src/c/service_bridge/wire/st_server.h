#ifndef ST_SERVER_H
#define ST_SERVER_H

#include "php.h"

typedef struct st_server st_server_t;

typedef enum {
	ST_EV_NONE = 0,
	ST_EV_MESSAGE,
	ST_EV_CALL,
	ST_EV_CLOSED
} st_event_kind_t;

typedef struct {
	st_event_kind_t kind;
	char conn_id[64];
	zval data;
	uint64_t req;
	int peer_fd;
	zend_bool canceled;
} st_server_event_t;

st_server_t *st_server_open(const char *path);
void st_server_close(st_server_t *s);
int st_server_poll(st_server_t *s, st_server_event_t *out, int timeout_ms);
int st_server_resolve(st_server_t *s, int peer_fd, uint64_t req, zval *data);
int st_server_reject(st_server_t *s, int peer_fd, uint64_t req, const char *code, const char *message);
void st_server_event_free(st_server_event_t *ev);

#endif
