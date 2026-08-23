#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_execute.h"
#include "internal.h"
#include "../async/async.h"
#include "wire/st_client.h"
#include "wire/st_server.h"
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define ST_POLYFILL_PROMISE "raidkon\\unified\\polyfill\\async\\Promise"

typedef struct {
	php_st_server_t *server;
	zend_object *server_obj;
	zend_long ms;
} sb_loop_ctx_t;

static sb_loop_ctx_t sb_loop_ctx;

static zend_class_entry *sb_lookup_polyfill_ce(const char *name)
{
	zend_string *cn = zend_string_init(name, strlen(name), 0);
	zend_class_entry *ce = zend_lookup_class(cn);
	zend_string_release(cn);
	return ce;
}

static double sb_now_seconds(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (double) tv.tv_sec + (double) tv.tv_usec / 1000000.0;
}

static zend_result sb_call_promise_deferred(zval *init, zval *return_value)
{
	zend_class_entry *ce = sb_lookup_polyfill_ce(ST_POLYFILL_PROMISE);
	zend_function *fn;

	if (!ce) {
		return FAILURE;
	}
	fn = zend_hash_str_find_ptr(&ce->function_table, "deferred", sizeof("deferred") - 1);
	if (!fn) {
		return FAILURE;
	}
	zend_call_known_function(fn, NULL, ce, return_value, 1, init, NULL);
	return EG(exception) ? FAILURE : SUCCESS;
}

static void sb_invoke_resolve(zval *resolve, zval *value)
{
	zend_fcall_info fci;
	zend_fcall_info_cache fcc;
	zval ret;

	if (zend_fcall_info_init(resolve, 0, &fci, &fcc, NULL, NULL) != SUCCESS) {
		return;
	}
	fci.param_count = 1;
	fci.params = value;
	fci.retval = &ret;
	zend_call_function(&fci, &fcc);
	zval_ptr_dtor(&ret);
}

static void sb_server_run_loop(php_st_server_t *s, zend_object *server_obj, zend_long ms, zval *resolve)
{
	double deadline = 0.0;
	zend_bool has_deadline = ms > 0;

	if (has_deadline) {
		deadline = sb_now_seconds() + ((double) ms / 1000.0);
	}

	while (1) {
		if (sb_server_is_closed(s)) {
			zval null;
			ZVAL_NULL(&null);
			sb_invoke_resolve(resolve, &null);
			return;
		}

		int poll_ms = 200;
		if (has_deadline) {
			int remain = (int) ((deadline - sb_now_seconds()) * 1000.0);
			if (remain <= 0) {
				zval null;
				ZVAL_NULL(&null);
				sb_invoke_resolve(resolve, &null);
				return;
			}
			if (poll_ms > remain) {
				poll_ms = remain;
			}
		}

		zval ev;
		if (sb_poll_event_into(s, server_obj, poll_ms, &ev) == SUCCESS) {
			if (sb_server_dispatch_event(s, &ev) == FAILURE) {
				zval_ptr_dtor(&ev);
				return;
			}
			zval_ptr_dtor(&ev);
		}
	}
}

static zend_object_handlers sb_client_handlers;
static zend_object_handlers sb_server_handlers;

static void sb_pending_dtor(void *ptr)
{
	zval *zv = (zval *)ptr;
	zval_ptr_dtor(zv);
}

static void sb_handler_dtor(void *ptr)
{
	zval *zv = (zval *)ptr;
	zval_ptr_dtor(zv);
}

static void sb_client_pool_dtor(zval *zv)
{
	st_client_t *c = Z_PTR_P(zv);
	if (!c) {
		return;
	}
	if (c->fd >= 0) {
		close(c->fd);
		c->fd = -1;
	}
	if (c->socket_path) {
		zend_string_release(c->socket_path);
		c->socket_path = NULL;
	}
	pefree(c, 1);
}

static zend_object *sb_client_create(zend_class_entry *ce)
{
	php_st_client_t *obj = ecalloc(1, sizeof(php_st_client_t) + zend_object_properties_size(ce));
	zend_object_std_init(&obj->std, ce);
	obj->std.handlers = ce->default_object_handlers;
	obj->ipc.fd = -1;
	obj->default_timeout = -1;
	zend_llist_init(&obj->pending, sizeof(zval), sb_pending_dtor, 0);
	return &obj->std;
}

static void sb_client_free(zend_object *obj)
{
	php_st_client_t *c = php_st_client_obj(obj);
	if (!c->persistent) {
		st_client_close(&c->ipc);
	}
	zend_llist_clean(&c->pending);
	zend_object_std_dtor(obj);
}

static zend_object *sb_server_create(zend_class_entry *ce)
{
	php_st_server_t *obj = ecalloc(1, sizeof(php_st_server_t) + zend_object_properties_size(ce));
	zend_object_std_init(&obj->std, ce);
	obj->std.handlers = ce->default_object_handlers;
	zend_llist_init(&obj->event_handlers, sizeof(zval), sb_handler_dtor, 0);
	obj->closed = 0;
	return &obj->std;
}

static void sb_server_free(zend_object *obj)
{
	php_st_server_t *s = php_st_server_obj(obj);
	if (s->srv) {
		st_server_close(s->srv);
		s->srv = NULL;
	}
	zend_llist_clean(&s->event_handlers);
	zend_object_std_dtor(obj);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Client_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, options, raidkon\\unified\\serviceBridge\\ClientOption, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Client_send, 0, 0, 0)
	ZEND_ARG_ARRAY_INFO(0, data, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Client_await, 0, 0, 0)
	ZEND_ARG_TYPE_INFO(0, timeout_ms, IS_LONG, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Server_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, options, raidkon\\unified\\serviceBridge\\ServerOption, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_ServerOption_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, socket, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_ClientOption_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, socket, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, timeout, IS_LONG, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Event_data, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Event_isCanceled, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Event_reject, 0, 0, 0)
	ZEND_ARG_TYPE_INFO(0, message, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Server_onEvent, 0, 0, 1)
	ZEND_ARG_INFO(0, callback)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_Server_loop, 0, 0, 0)
	ZEND_ARG_TYPE_INFO(0, ms, IS_LONG, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_server_dispatch_internal, 0, 0, 2)
	ZEND_ARG_OBJ_INFO(0, server, raidkon\\unified\\serviceBridge\\Server, 0)
	ZEND_ARG_INFO(0, event)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_server_is_closed_internal, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, server, raidkon\\unified\\serviceBridge\\Server, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_server_poll_internal, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, server, raidkon\\unified\\serviceBridge\\Server, 0)
	ZEND_ARG_TYPE_INFO(0, timeout_ms, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_sb_server_loop_executor, 0, 0, 2)
	ZEND_ARG_INFO(0, resolve)
	ZEND_ARG_INFO(0, reject)
ZEND_END_ARG_INFO()

PHP_FUNCTION(__st_server_is_closed)
{
	zval *server_zv;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(server_zv, sb_ce_server)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(sb_server_is_closed(php_st_server_obj(Z_OBJ_P(server_zv))));
}

PHP_FUNCTION(__st_server_dispatch_event)
{
	zval *server_zv, *event_zv;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(server_zv, sb_ce_server)
		Z_PARAM_ZVAL(event_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (sb_server_dispatch_event(php_st_server_obj(Z_OBJ_P(server_zv)), event_zv) == FAILURE) {
		RETURN_FALSE;
	}
	RETURN_TRUE;
}

PHP_FUNCTION(__st_server_poll_internal)
{
	zval *server_zv;
	zend_long timeout_ms = 100;
	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_OBJECT_OF_CLASS(server_zv, sb_ce_server)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(timeout_ms)
	ZEND_PARSE_PARAMETERS_END();

	php_st_server_t *s = php_st_server_obj(Z_OBJ_P(server_zv));
	zval ev;
	if (sb_poll_event_into(s, Z_OBJ_P(server_zv), (int)timeout_ms, &ev) == FAILURE) {
		RETURN_FALSE;
	}
	RETURN_ZVAL(&ev, 1, 1);
}

PHP_FUNCTION(__st_server_loop_executor)
{
	zval *resolve, *reject;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_ZVAL(resolve)
		Z_PARAM_ZVAL(reject)
	ZEND_PARSE_PARAMETERS_END();

	(void) reject;
	sb_server_run_loop(sb_loop_ctx.server, sb_loop_ctx.server_obj, sb_loop_ctx.ms, resolve);
}

PHP_METHOD(Client, __construct)
{
	zval *options;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(options, sb_ce_client_option)
	ZEND_PARSE_PARAMETERS_END();

	zend_string *path = sb_option_socket(Z_OBJ_P(options));
	if (!path) {
		zend_throw_exception(sb_ce_socket_exception, "empty socket path", 0);
		RETURN_THROWS();
	}

	php_st_client_t *c = php_st_client_obj(Z_OBJ_P(ZEND_THIS));
	c->default_timeout = sb_option_timeout(Z_OBJ_P(options));

	if (sb_client_pool) {
		st_client_t *cached = zend_hash_find_ptr(sb_client_pool, path);
		if (cached && cached->fd >= 0) {
			c->ipc = *cached;
			c->ipc.socket_path = zend_string_copy(cached->socket_path);
			c->persistent = 1;
			c->last_io = time(NULL);
			RETURN_NULL();
		}
	}

	if (st_client_open(&c->ipc, ZSTR_VAL(path)) == FAILURE) {
		zend_throw_exception(sb_ce_socket_exception, "connect or handshake failed", 0);
		RETURN_THROWS();
	}
	c->last_io = time(NULL);
	c->persistent = 1;

	if (sb_client_pool) {
		st_client_t *slot = pemalloc(sizeof(st_client_t), 1);
		*slot = c->ipc;
		slot->socket_path = zend_string_copy(c->ipc.socket_path);
		zval zv;
		ZVAL_PTR(&zv, slot);
		zend_hash_update(sb_client_pool, path, &zv);
	}
}

PHP_METHOD(Client, send)
{
	zval *param = NULL;
	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ARRAY_OR_NULL(param)
	ZEND_PARSE_PARAMETERS_END();

	zval frozen;
	zval *data = sb_freeze_array_arg(param, &frozen);
	php_st_client_t *c = php_st_client_obj(Z_OBJ_P(ZEND_THIS));
	sb_client_maybe_ping(c);

	zend_object *wire = sb_wire_create_promise(c, 0, data);
	if (!wire) {
		zval_ptr_dtor(&frozen);
		RETURN_THROWS();
	}
	ZVAL_OBJ(return_value, wire);
	{
		zval copy;
		ZVAL_COPY(&copy, return_value);
		zend_llist_add_element(&c->pending, &copy);
	}
	zval_ptr_dtor(&frozen);
}

PHP_METHOD(Client, call)
{
	zval *param = NULL;
	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ARRAY_OR_NULL(param)
	ZEND_PARSE_PARAMETERS_END();

	zval frozen;
	zval *data = sb_freeze_array_arg(param, &frozen);
	php_st_client_t *c = php_st_client_obj(Z_OBJ_P(ZEND_THIS));
	sb_client_maybe_ping(c);

	zend_object *wire = sb_wire_create_promise(c, 1, data);
	if (!wire) {
		zval_ptr_dtor(&frozen);
		RETURN_THROWS();
	}
	ZVAL_OBJ(return_value, wire);
	{
		zval copy;
		ZVAL_COPY(&copy, return_value);
		zend_llist_add_element(&c->pending, &copy);
	}
	zval_ptr_dtor(&frozen);
}

PHP_METHOD(Client, await)
{
	zval *timeout_param = NULL;
	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(timeout_param)
	ZEND_PARSE_PARAMETERS_END();

	php_st_client_t *c = php_st_client_obj(Z_OBJ_P(ZEND_THIS));
	zend_long saved_timeout = c->default_timeout;
	zend_long timeout_ms = sb_resolve_timeout(c, timeout_param);
	if (timeout_param && Z_TYPE_P(timeout_param) != IS_NULL) {
		c->default_timeout = timeout_ms;
	}
	for (zend_llist_element *el = c->pending.head; el; el = el->next) {
		zval *pv = (zval *)el->data;
		sb_wire_promise_settle(Z_OBJ_P(pv));
		if (EG(exception)) {
			c->default_timeout = saved_timeout;
			RETURN_THROWS();
		}
	}
	c->default_timeout = saved_timeout;
	zend_llist_clean(&c->pending);
}

PHP_METHOD(EventNewMessage, data)
{
	php_st_event_t *e = php_st_event_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_ZVAL(&e->ev.data, 1, 0);
}

PHP_METHOD(EventNewCall, data)
{
	php_st_event_t *e = php_st_event_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_ZVAL(&e->ev.data, 1, 0);
}

PHP_METHOD(EventNewCall, isCanceled)
{
	RETURN_FALSE;
}

PHP_METHOD(EventNewCall, resolve)
{
	zval *data = NULL;
	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ARRAY_OR_NULL(data)
	ZEND_PARSE_PARAMETERS_END();

	php_st_event_t *e = php_st_event_obj(Z_OBJ_P(ZEND_THIS));
	php_st_server_t *s = php_st_server_obj(Z_OBJ(e->server_zv));
	zval frozen;
	zval *body = sb_freeze_array_arg(data, &frozen);
	if (st_server_resolve(s->srv, e->ev.peer_fd, e->ev.req, body) == FAILURE) {
		zval_ptr_dtor(&frozen);
		RETURN_FALSE;
	}
	zval_ptr_dtor(&frozen);
	st_server_event_free(&e->ev);
	RETURN_TRUE;
}

PHP_METHOD(EventNewCall, reject)
{
	zend_string *msg = NULL;
	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR(msg)
	ZEND_PARSE_PARAMETERS_END();

	php_st_event_t *e = php_st_event_obj(Z_OBJ_P(ZEND_THIS));
	php_st_server_t *s = php_st_server_obj(Z_OBJ(e->server_zv));
	const char *m = msg ? ZSTR_VAL(msg) : "rejected";
	if (st_server_reject(s->srv, e->ev.peer_fd, e->ev.req, "error", m) == FAILURE) {
		RETURN_FALSE;
	}
	st_server_event_free(&e->ev);
	RETURN_TRUE;
}

PHP_METHOD(Server, __construct)
{
	zval *options;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(options, sb_ce_server_option)
	ZEND_PARSE_PARAMETERS_END();

	zend_string *path = sb_option_socket(Z_OBJ_P(options));
	if (!path) {
		zend_throw_exception(sb_ce_socket_exception, "empty socket path", 0);
		RETURN_THROWS();
	}
	php_st_server_t *s = php_st_server_obj(Z_OBJ_P(ZEND_THIS));
	s->srv = st_server_open(ZSTR_VAL(path));
	if (!s->srv) {
		zend_throw_exception(sb_ce_socket_exception, "listen failed", 0);
		RETURN_THROWS();
	}
}

PHP_METHOD(ServerOption, __construct)
{
	zend_string *socket;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(socket)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_str(sb_ce_server_option, Z_OBJ_P(ZEND_THIS), ZEND_STRL("socket"), socket);
}

PHP_METHOD(ClientOption, __construct)
{
	zend_string *socket;
	zval *timeout = NULL;
	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(socket)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(timeout)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_str(sb_ce_client_option, Z_OBJ_P(ZEND_THIS), ZEND_STRL("socket"), socket);
	if (timeout) {
		zend_update_property(sb_ce_client_option, Z_OBJ_P(ZEND_THIS), ZEND_STRL("timeout"), timeout);
	} else {
		zval null;
		ZVAL_NULL(&null);
		zend_update_property(sb_ce_client_option, Z_OBJ_P(ZEND_THIS), ZEND_STRL("timeout"), &null);
	}
}

PHP_METHOD(Server, onEvent)
{
	zval *callback;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	zend_fcall_info fci;
	zend_fcall_info_cache fcc;
	if (zend_fcall_info_init(callback, 0, &fci, &fcc, NULL, NULL) != SUCCESS) {
		zend_throw_exception(zend_ce_type_error, "onEvent() expects a valid callback", 0);
		RETURN_THROWS();
	}

	php_st_server_t *s = php_st_server_obj(Z_OBJ_P(ZEND_THIS));
	zval copy;
	ZVAL_COPY(&copy, callback);
	zend_llist_add_element(&s->event_handlers, &copy);
}

PHP_METHOD(Server, loop)
{
	zend_long ms = 0;
	zval callable, deferred_ret;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(ms)
	ZEND_PARSE_PARAMETERS_END();

	if (!sb_lookup_polyfill_ce(ST_POLYFILL_PROMISE)) {
		zend_throw_exception(zend_ce_exception, "polyfill async Promise is not loaded", 0);
		RETURN_THROWS();
	}

	sb_loop_ctx.server = php_st_server_obj(Z_OBJ_P(ZEND_THIS));
	sb_loop_ctx.server_obj = Z_OBJ_P(ZEND_THIS);
	sb_loop_ctx.ms = ms;

	ZVAL_STRING(&callable, "__st_server_loop_executor");
	if (sb_call_promise_deferred(&callable, &deferred_ret) != SUCCESS) {
		zval_ptr_dtor(&callable);
		zend_throw_exception(zend_ce_exception, "polyfill async Promise::deferred failed", 0);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&callable);

	RETVAL_COPY(&deferred_ret);
	zval_ptr_dtor(&deferred_ret);
}

PHP_METHOD(Server, close)
{
	php_st_server_t *s = php_st_server_obj(Z_OBJ_P(ZEND_THIS));
	s->closed = 1;
	if (s->srv) {
		st_server_close(s->srv);
		s->srv = NULL;
	}
}

static const zend_function_entry sb_client_methods[] = {
	ZEND_ME(Client, __construct, arginfo_sb_Client_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(Client, send, arginfo_sb_Client_send, ZEND_ACC_PUBLIC)
	ZEND_ME(Client, call, arginfo_sb_Client_send, ZEND_ACC_PUBLIC)
	ZEND_ME(Client, await, arginfo_sb_Client_await, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry sb_server_option_methods[] = {
	ZEND_ME(ServerOption, __construct, arginfo_sb_ServerOption_construct, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry sb_client_option_methods[] = {
	ZEND_ME(ClientOption, __construct, arginfo_sb_ClientOption_construct, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry sb_server_methods[] = {
	ZEND_ME(Server, __construct, arginfo_sb_Server_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(Server, onEvent, arginfo_sb_Server_onEvent, ZEND_ACC_PUBLIC)
	ZEND_ME(Server, loop, arginfo_sb_Server_loop, ZEND_ACC_PUBLIC)
	ZEND_ME(Server, close, arginfo_sb_Event_data, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry sb_event_message_methods[] = {
	ZEND_ME(EventNewMessage, data, arginfo_sb_Event_data, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry sb_event_call_methods[] = {
	ZEND_ME(EventNewCall, data, arginfo_sb_Event_data, ZEND_ACC_PUBLIC)
	ZEND_ME(EventNewCall, isCanceled, arginfo_sb_Event_isCanceled, ZEND_ACC_PUBLIC)
	ZEND_ME(EventNewCall, resolve, arginfo_sb_Client_send, ZEND_ACC_PUBLIC)
	ZEND_ME(EventNewCall, reject, arginfo_sb_Event_reject, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry sb_internal_functions[] = {
	PHP_FE(__st_server_poll_internal, arginfo_sb_server_poll_internal)
	PHP_FE(__st_server_is_closed, arginfo_sb_server_is_closed_internal)
	PHP_FE(__st_server_dispatch_event, arginfo_sb_server_dispatch_internal)
	PHP_FE(__st_server_loop_executor, arginfo_sb_server_loop_executor)
	PHP_FE_END
};

void raidkon_unified_service_bridge_register_classes(int module_number)
{
	sb_client_handlers = *zend_get_std_object_handlers();
	sb_client_handlers.offset = XtOffsetOf(php_st_client_t, std);
	sb_client_handlers.free_obj = sb_client_free;

	sb_server_handlers = *zend_get_std_object_handlers();
	sb_server_handlers.offset = XtOffsetOf(php_st_server_t, std);
	sb_server_handlers.free_obj = sb_server_free;

	sb_event_handlers_init();

	zend_register_functions(NULL, sb_internal_functions, NULL, MODULE_PERSISTENT);

	zend_class_entry ce_client_tmp, ce_server_tmp, ce_ex_tmp;
	zend_class_entry ce_em_tmp, ce_ec_tmp, ce_so_tmp, ce_co_tmp;

	INIT_CLASS_ENTRY(ce_so_tmp, ST_SB_NS "\\ServerOption", sb_server_option_methods);
	sb_ce_server_option = zend_register_internal_class(&ce_so_tmp);
	zend_declare_property_string(sb_ce_server_option, "socket", sizeof("socket") - 1, "", ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce_co_tmp, ST_SB_NS "\\ClientOption", sb_client_option_methods);
	sb_ce_client_option = zend_register_internal_class(&ce_co_tmp);
	zend_declare_property_string(sb_ce_client_option, "socket", sizeof("socket") - 1, "", ZEND_ACC_PUBLIC);
	zend_declare_property_null(sb_ce_client_option, "timeout", sizeof("timeout") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce_client_tmp, ST_SB_NS "\\Client", sb_client_methods);
	sb_ce_client = zend_register_internal_class(&ce_client_tmp);
	sb_ce_client->create_object = sb_client_create;
	sb_ce_client->default_object_handlers = &sb_client_handlers;

	INIT_CLASS_ENTRY(ce_server_tmp, ST_SB_NS "\\Server", sb_server_methods);
	sb_ce_server = zend_register_internal_class(&ce_server_tmp);
	sb_ce_server->create_object = sb_server_create;
	sb_ce_server->default_object_handlers = &sb_server_handlers;

	INIT_CLASS_ENTRY(ce_em_tmp, ST_SB_NS "\\EventNewMessage", sb_event_message_methods);
	sb_ce_event_message = zend_register_internal_class(&ce_em_tmp);
	sb_ce_event_message->create_object = sb_event_create_obj;
	sb_ce_event_message->default_object_handlers = sb_event_handlers_ptr();

	INIT_CLASS_ENTRY(ce_ec_tmp, ST_SB_NS "\\EventNewCall", sb_event_call_methods);
	sb_ce_event_call = zend_register_internal_class(&ce_ec_tmp);
	sb_ce_event_call->create_object = sb_event_create_obj;
	sb_ce_event_call->default_object_handlers = sb_event_handlers_ptr();

	INIT_CLASS_ENTRY(ce_ex_tmp, ST_SB_NS "\\exceptions\\SocketException", NULL);
	sb_ce_socket_exception = zend_register_internal_class_ex(&ce_ex_tmp, zend_ce_exception);

	sb_client_pool = pemalloc(sizeof(HashTable), 1);
	zend_hash_init(sb_client_pool, 8, NULL, sb_client_pool_dtor, 1);

	(void) module_number;
}
