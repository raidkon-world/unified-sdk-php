#ifndef RAIDKON_UNIFIED_SERVICE_BRIDGE_INTERNAL_H
#define RAIDKON_UNIFIED_SERVICE_BRIDGE_INTERNAL_H

#include "php.h"
#include "wire/st_client.h"
#include "wire/st_server.h"

#define ST_SB_NS "raidkon\\unified\\serviceBridge"
#define ST_ASYNC_NS "raidkon\\unified\\async"

typedef struct {
	st_client_t ipc;
	zend_object std;
	zend_llist pending;
	time_t last_io;
	zend_bool persistent;
	zend_long default_timeout;
} php_st_client_t;

typedef struct {
	st_server_t *srv;
	zend_object std;
	zend_llist event_handlers;
	zend_bool closed;
} php_st_server_t;

typedef struct {
	zend_object std;
	st_server_event_t ev;
	zval server_zv;
} php_st_event_t;

static inline php_st_client_t *php_st_client_obj(zend_object *obj)
{
	return (php_st_client_t *)((char *)obj - XtOffsetOf(php_st_client_t, std));
}

static inline php_st_server_t *php_st_server_obj(zend_object *obj)
{
	return (php_st_server_t *)((char *)obj - XtOffsetOf(php_st_server_t, std));
}

static inline php_st_event_t *php_st_event_obj(zend_object *obj)
{
	return (php_st_event_t *)((char *)obj - XtOffsetOf(php_st_event_t, std));
}

extern zend_class_entry *sb_ce_client;
extern zend_class_entry *sb_ce_server;
extern zend_class_entry *sb_ce_server_option;
extern zend_class_entry *sb_ce_client_option;
extern zend_class_entry *sb_ce_socket_exception;
extern zend_class_entry *sb_ce_event_message;
extern zend_class_entry *sb_ce_event_call;

extern HashTable *sb_client_pool;

zend_object *sb_wire_create_promise(php_st_client_t *owner, zend_bool is_call, zval *data);
void sb_wire_promise_settle(zend_object *promise);
void sb_call_promise_cancel(zend_object *promise);
zend_bool sb_is_wire_promise(zend_object *obj);
int sb_server_dispatch_event(php_st_server_t *s, zval *event);
zend_bool sb_server_is_closed(php_st_server_t *s);

zval *sb_freeze_array_arg(zval *param, zval *storage);
zend_string *sb_option_socket(zend_object *opt);
zend_long sb_option_timeout(zend_object *opt);
zend_long sb_resolve_timeout(php_st_client_t *c, zval *timeout_param);
void sb_client_maybe_ping(php_st_client_t *c);
int sb_poll_event_into(php_st_server_t *s, zend_object *server_obj, int timeout_ms, zval *out);
zend_object *sb_event_create_obj(zend_class_entry *ce);
void sb_event_handlers_init(void);
zend_object_handlers *sb_event_handlers_ptr(void);

#endif
