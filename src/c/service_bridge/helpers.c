#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_execute.h"
#include "../extension.h"
#include "../extension_globals.h"
#include "internal.h"
#include "wire/st_msgpack.h"
#include <time.h>

ZEND_EXTERN_MODULE_GLOBALS(raidkon_unified)

zend_class_entry *sb_ce_client;
zend_class_entry *sb_ce_server;
zend_class_entry *sb_ce_server_option;
zend_class_entry *sb_ce_client_option;
zend_class_entry *sb_ce_socket_exception;
zend_class_entry *sb_ce_event_message;
zend_class_entry *sb_ce_event_call;
HashTable *sb_client_pool;

zval *sb_freeze_array_arg(zval *param, zval *storage)
{
	if (param && Z_TYPE_P(param) == IS_ARRAY) {
		ZVAL_ARR(storage, zend_array_dup(Z_ARRVAL_P(param)));
		return storage;
	}
	array_init(storage);
	return storage;
}

zend_string *sb_option_socket(zend_object *opt)
{
	zval *zv = zend_read_property(opt->ce, opt, "socket", sizeof("socket") - 1, 0, NULL);
	if (!zv || Z_TYPE_P(zv) != IS_STRING || Z_STRLEN_P(zv) == 0) {
		return NULL;
	}
	return Z_STR_P(zv);
}

zend_long sb_option_timeout(zend_object *opt)
{
	zval *zv = zend_read_property(opt->ce, opt, "timeout", sizeof("timeout") - 1, 0, NULL);
	if (!zv || Z_TYPE_P(zv) == IS_NULL) {
		return -1;
	}
	return Z_LVAL_P(zv);
}

zend_long sb_resolve_timeout(php_st_client_t *c, zval *timeout_param)
{
	if (timeout_param && Z_TYPE_P(timeout_param) != IS_NULL) {
		return Z_LVAL_P(timeout_param);
	}
	if (c->default_timeout >= 0) {
		return c->default_timeout;
	}
	return 0;
}

void sb_client_maybe_ping(php_st_client_t *c)
{
	if (c->ipc.fd < 0 || RAIDKON_UNIFIED_G(socket_bridge_ping_interval) <= 0) {
		return;
	}
	time_t now = time(NULL);
	if (c->last_io > 0 && (now - c->last_io) < RAIDKON_UNIFIED_G(socket_bridge_ping_interval)) {
		return;
	}
	zval empty;
	array_init(&empty);
	uint8_t *packed = NULL;
	size_t packed_len = 0;
	if (st_mp_pack_env("ping", c->ipc.conn_id, 0, &empty, &packed, &packed_len) == SUCCESS) {
		st_frame_write(c->ipc.fd, ST_FRAME_CTRL, packed, packed_len);
		free(packed);
	}
	zval_ptr_dtor(&empty);
	c->last_io = now;
}

static zend_object_handlers sb_event_handlers;

static void sb_event_free(zend_object *obj)
{
	php_st_event_t *e = php_st_event_obj(obj);
	st_server_event_free(&e->ev);
	zval_ptr_dtor(&e->server_zv);
	zend_object_std_dtor(obj);
}

zend_object *sb_event_create_obj(zend_class_entry *ce)
{
	php_st_event_t *obj = ecalloc(1, sizeof(php_st_event_t) + zend_object_properties_size(ce));
	zend_object_std_init(&obj->std, ce);
	obj->std.handlers = ce->default_object_handlers;
	ZVAL_UNDEF(&obj->server_zv);
	memset(&obj->ev, 0, sizeof(obj->ev));
	return &obj->std;
}

int sb_poll_event_into(php_st_server_t *s, zend_object *server_obj, int timeout_ms, zval *out)
{
	if (!s->srv) {
		return FAILURE;
	}
	st_server_event_t ev;
	if (st_server_poll(s->srv, &ev, timeout_ms) == FAILURE) {
		return FAILURE;
	}
	if (ev.kind == ST_EV_CLOSED) {
		st_server_event_free(&ev);
		return FAILURE;
	}
	zend_class_entry *ev_ce = (ev.kind == ST_EV_CALL) ? sb_ce_event_call : sb_ce_event_message;
	zend_object *obj = sb_event_create_obj(ev_ce);
	php_st_event_t *pe = php_st_event_obj(obj);
	pe->ev = ev;
	ZVAL_OBJ_COPY(&pe->server_zv, server_obj);
	ZVAL_OBJ(out, obj);
	return SUCCESS;
}

void sb_event_handlers_init(void)
{
	sb_event_handlers = *zend_get_std_object_handlers();
	sb_event_handlers.offset = XtOffsetOf(php_st_event_t, std);
	sb_event_handlers.free_obj = sb_event_free;
}

zend_object_handlers *sb_event_handlers_ptr(void)
{
	return &sb_event_handlers;
}

zend_bool sb_server_is_closed(php_st_server_t *s)
{
	return s->closed || s->srv == NULL;
}

int sb_server_dispatch_event(php_st_server_t *s, zval *event)
{
	if (sb_server_is_closed(s)) {
		return FAILURE;
	}
	for (zend_llist_element *el = s->event_handlers.head; el; el = el->next) {
		zval *handler = (zval *)el->data;
		zend_fcall_info fci;
		zend_fcall_info_cache fcc;
		if (zend_fcall_info_init(handler, 0, &fci, &fcc, NULL, NULL) != SUCCESS) {
			continue;
		}
		zval ret, arg;
		ZVAL_COPY(&arg, event);
		fci.param_count = 1;
		fci.params = &arg;
		fci.retval = &ret;
		zend_call_function(&fci, &fcc);
		zval_ptr_dtor(&arg);
		if (EG(exception)) {
			zval_ptr_dtor(&ret);
			return FAILURE;
		}
		zval_ptr_dtor(&ret);
	}
	return SUCCESS;
}
