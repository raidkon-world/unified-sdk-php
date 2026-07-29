#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_execute.h"
#include "Zend/zend_interfaces.h"
#include "async.h"
#include "../service_bridge/internal.h"
#include "../service_bridge/wire/st_client.h"
#include "../service_bridge/wire/st_msgpack.h"

#define ST_POLYFILL_PROMISE "raidkon\\unified\\polyfill\\async\\Promise"
#define ST_POLYFILL_CALL_PROMISE "raidkon\\unified\\polyfill\\async\\CallPromise"

typedef struct {
	zval call_data;
	zend_bool is_call;
	php_st_client_t *owner;
	uint64_t call_req;
	zend_bool canceled;
	zend_bool settled;
} sb_wire_state_t;

static HashTable sb_wire_states;

static void sb_wire_state_dtor(zval *zv)
{
	sb_wire_state_t *st = Z_PTR_P(zv);
	if (!st) {
		return;
	}
	zval_ptr_dtor(&st->call_data);
	pefree(st, 1);
}

static sb_wire_state_t *sb_wire_state_lookup(zend_object *obj)
{
	return (sb_wire_state_t *)zend_hash_index_find_ptr(&sb_wire_states, (zend_ulong)(uintptr_t)obj);
}

static zend_class_entry *sb_lookup_polyfill_ce(const char *name)
{
	zend_string *cn = zend_string_init(name, strlen(name), 0);
	zend_class_entry *ce = zend_lookup_class(cn);
	zend_string_release(cn);
	return ce;
}

static void sb_promise_invoke(zend_object *promise, const char *method, zval *arg, zval *ret)
{
	zval obj, a1, a2;
	ZVAL_OBJ(&obj, promise);
	ZVAL_UNDEF(&a1);
	ZVAL_UNDEF(&a2);
	if (arg) {
		ZVAL_COPY(&a1, arg);
		zend_call_method(promise, Z_OBJCE(obj), NULL, method, strlen(method), ret, 1, &a1, &a2);
		zval_ptr_dtor(&a1);
	} else {
		zend_call_method(promise, Z_OBJCE(obj), NULL, method, strlen(method), ret, 0, &a1, &a2);
	}
}

static void sb_promise_reject(zend_object *promise, const char *message)
{
	zval ex, ret, arg, unused, msg;
	object_init_ex(&ex, zend_ce_exception);
	ZVAL_STRING(&msg, message);
	zend_call_method(Z_OBJ(ex), Z_OBJCE(ex), NULL, "__construct", sizeof("__construct") - 1, &ret, 1, &msg, &unused);
	zval_ptr_dtor(&msg);
	zval_ptr_dtor(&ret);
	ZVAL_OBJ(&arg, Z_OBJ(ex));
	sb_promise_invoke(promise, "reject", &arg, &ret);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&ex);
}

static void sb_promise_resolve(zend_object *promise, zval *value)
{
	zval ret;
	sb_promise_invoke(promise, "resolve", value, &ret);
	zval_ptr_dtor(&ret);
}

void sb_wire_rinit(void)
{
	zend_hash_init(&sb_wire_states, 8, NULL, sb_wire_state_dtor, 0);
}

void sb_wire_rshutdown(void)
{
	zend_hash_destroy(&sb_wire_states);
}

zend_bool sb_is_wire_promise(zend_object *obj)
{
	return sb_wire_state_lookup(obj) != NULL;
}

zend_object *sb_wire_create_promise(php_st_client_t *owner, zend_bool is_call, zval *data)
{
	zend_class_entry *ce = sb_lookup_polyfill_ce(is_call ? ST_POLYFILL_CALL_PROMISE : ST_POLYFILL_PROMISE);
	if (!ce) {
		zend_throw_exception(zend_ce_exception, "polyfill async Promise classes are not loaded", 0);
		return NULL;
	}

	zval obj_zv;
	object_init_ex(&obj_zv, ce);
	zend_object *obj = Z_OBJ(obj_zv);
	sb_wire_state_t *st = pemalloc(sizeof(sb_wire_state_t), 1);
	ZVAL_COPY(&st->call_data, data);
	st->is_call = is_call;
	st->owner = owner;
	st->call_req = 0;
	st->canceled = 0;
	st->settled = 0;
	zend_hash_index_add_ptr(&sb_wire_states, (zend_ulong)(uintptr_t)obj, st);
	GC_ADDREF(obj);
	zval_ptr_dtor(&obj_zv);
	return obj;
}

void sb_wire_promise_settle(zend_object *promise)
{
	sb_wire_state_t *st = sb_wire_state_lookup(promise);
	if (!st || st->settled) {
		return;
	}
	st->settled = 1;

	if (!st->owner) {
		sb_promise_reject(promise, "invalid wire promise");
		zend_hash_index_del(&sb_wire_states, (zend_ulong)(uintptr_t)promise);
		return;
	}

	sb_client_maybe_ping(st->owner);
	zend_long timeout_ms = 0;
	if (st->owner->default_timeout >= 0) {
		timeout_ms = st->owner->default_timeout;
	}

	if (st->is_call) {
		zval result;
		if (st_client_call_sync(&st->owner->ipc, &st->call_data, &result, (int)timeout_ms) == FAILURE) {
			sb_promise_reject(promise, st->canceled ? "call canceled" : "call failed or timed out");
		} else {
			sb_promise_resolve(promise, &result);
			zval_ptr_dtor(&result);
		}
	} else if (st_client_send_sync(&st->owner->ipc, &st->call_data) == FAILURE) {
		sb_promise_reject(promise, "send failed");
	} else {
		zval ok;
		ZVAL_TRUE(&ok);
		sb_promise_resolve(promise, &ok);
	}

	zend_hash_index_del(&sb_wire_states, (zend_ulong)(uintptr_t)promise);
}

void sb_call_promise_cancel(zend_object *promise)
{
	sb_wire_state_t *st = sb_wire_state_lookup(promise);
	if (!st || st->settled) {
		return;
	}
	st->canceled = 1;
	if (st->call_req > 0 && st->owner && st->owner->ipc.fd >= 0) {
		uint8_t *packed = NULL;
		size_t packed_len = 0;
		zval empty;
		array_init(&empty);
		st_mp_pack_env("call.cancel", st->owner->ipc.conn_id, st->call_req, &empty, &packed, &packed_len);
		st_frame_write(st->owner->ipc.fd, ST_FRAME_CTRL, packed, packed_len);
		free(packed);
		zval_ptr_dtor(&empty);
	}
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_st_wire_promise_settle, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, promise, raidkon\\unified\\polyfill\\async\\Promise, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_st_call_promise_cancel, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, promise, raidkon\\unified\\polyfill\\async\\CallPromise, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(__st_wire_promise_settle)
{
	zval *promise_zv;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(promise_zv)
	ZEND_PARSE_PARAMETERS_END();

	sb_wire_promise_settle(Z_OBJ_P(promise_zv));
}

PHP_FUNCTION(__st_call_promise_cancel)
{
	zval *promise_zv;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(promise_zv)
	ZEND_PARSE_PARAMETERS_END();

	sb_call_promise_cancel(Z_OBJ_P(promise_zv));
}

static const zend_function_entry sb_wire_internal_functions[] = {
	PHP_FE(__st_wire_promise_settle, arginfo_st_wire_promise_settle)
	PHP_FE(__st_call_promise_cancel, arginfo_st_call_promise_cancel)
	PHP_FE_END
};

void raidkon_unified_async_minit(int module_number, int module_type)
{
	(void) module_number;
	(void) module_type;
	zend_register_functions(NULL, sb_wire_internal_functions, NULL, MODULE_PERSISTENT);
}
