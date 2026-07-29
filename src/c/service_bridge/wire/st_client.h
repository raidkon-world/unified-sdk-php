#ifndef ST_CLIENT_H
#define ST_CLIENT_H

#include "php.h"

typedef struct {
	int fd; /* -1 when closed */
	char conn_id[64];
	char role[16];
	uint64_t next_req;
	zend_string *socket_path;
} st_client_t;

int st_client_open(st_client_t *c, const char *path);
void st_client_close(st_client_t *c);
int st_client_send_sync(st_client_t *c, zval *data);
int st_client_call_sync(st_client_t *c, zval *data, zval *result_out, int timeout_ms);

#endif
