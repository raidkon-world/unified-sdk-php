#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "Zend/zend_gc.h"
#include "async_internal.h"

zend_class_entry *raidkon_polyfill_promise_ce;

static zend_object_handlers raidkon_promise_object_handlers;

static zend_object *raidkon_promise_create_object(zend_class_entry *ce)
{
	raidkon_promise_obj *promise = zend_object_alloc(sizeof(raidkon_promise_obj), ce);

	zend_object_std_init(&promise->std, ce);
	object_properties_init(&promise->std, ce);
	promise->std.handlers = &raidkon_promise_object_handlers;

	raidkon_promise_init_state(promise);

	return &promise->std;
}

static void raidkon_promise_free_object(zend_object *obj)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(obj);
	zval value, reason, waiters, on_settle, ctor_executor;

	/* Отцепляем поля до std_dtor: destructor Exception из reason не должен видеть полуживой Promise. */
	ZVAL_COPY_VALUE(&value, &promise->value);
	ZVAL_COPY_VALUE(&reason, &promise->reason);
	ZVAL_COPY_VALUE(&waiters, &promise->waiters);
	ZVAL_COPY_VALUE(&on_settle, &promise->on_settle);
	ZVAL_COPY_VALUE(&ctor_executor, &promise->ctor_executor);
	ZVAL_UNDEF(&promise->value);
	ZVAL_UNDEF(&promise->reason);
	ZVAL_UNDEF(&promise->waiters);
	ZVAL_UNDEF(&promise->on_settle);
	ZVAL_UNDEF(&promise->ctor_executor);

	zend_object_std_dtor(obj);

	zval_ptr_dtor(&reason);
	zval_ptr_dtor(&value);
	zval_ptr_dtor(&waiters);
	zval_ptr_dtor(&on_settle);
	zval_ptr_dtor(&ctor_executor);
}

static HashTable *raidkon_promise_get_gc(zend_object *obj, zval **table, int *n)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(obj);
	zend_get_gc_buffer *gc_buffer = zend_get_gc_buffer_create();

	/* *table должен указывать на непрерывный массив zval, а не на массив указателей.
	 * Exception.trace держит Promise, Promise держит reason — цикл собирается только через get_gc. */
	zend_get_gc_buffer_add_zval(gc_buffer, &promise->value);
	zend_get_gc_buffer_add_zval(gc_buffer, &promise->reason);
	zend_get_gc_buffer_add_zval(gc_buffer, &promise->waiters);
	zend_get_gc_buffer_add_zval(gc_buffer, &promise->on_settle);
	zend_get_gc_buffer_add_zval(gc_buffer, &promise->ctor_executor);
	zend_get_gc_buffer_use(gc_buffer, table, n);

	return obj->properties;
}

void raidkon_promise_init_state(raidkon_promise_obj *promise)
{
	promise->pending = 1;
	promise->fulfilled = 0;
	ZVAL_UNDEF(&promise->value);
	ZVAL_UNDEF(&promise->reason);
	array_init(&promise->waiters);
	array_init(&promise->on_settle);
	ZVAL_UNDEF(&promise->ctor_executor);
}

zend_object *raidkon_promise_create_pending(void)
{
	return raidkon_promise_create_object(raidkon_polyfill_promise_ce);
}

zend_result raidkon_async_array_callable(zval *callable, zend_object *obj, const char *method)
{
	zval obj_zv, method_zv;

	ZVAL_OBJ(&obj_zv, obj);
	GC_ADDREF(obj);
	ZVAL_STRING(&method_zv, method);
	array_init(callable);
	add_index_zval(callable, 0, &obj_zv);
	add_index_zval(callable, 1, &method_zv);

	return SUCCESS;
}

static void raidkon_promise_settle(raidkon_promise_obj *promise, zend_bool fulfilled, zval *payload)
{
	zval *fiber_zv;
	zval *listener_zv;

	if (!promise->pending) {
		return;
	}

	promise->pending = 0;
	promise->fulfilled = fulfilled;

	if (fulfilled) {
		ZVAL_COPY(&promise->value, payload);
	} else if (Z_TYPE_P(payload) == IS_OBJECT && instanceof_function(Z_OBJCE_P(payload), zend_ce_throwable)) {
		ZVAL_COPY(&promise->reason, payload);
	} else {
		zval ex;
		object_init_ex(&ex, zend_ce_exception);
		if (Z_TYPE_P(payload) == IS_STRING) {
			zend_update_property_str(zend_ce_exception, Z_OBJ(ex), "message", sizeof("message") - 1, Z_STR_P(payload));
		}
		ZVAL_OBJ(&promise->reason, Z_OBJ(ex));
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(promise->waiters), fiber_zv) {
		if (Z_TYPE_P(fiber_zv) == IS_OBJECT) {
			raidkon_event_loop_schedule(Z_OBJ_P(fiber_zv));
		}
	} ZEND_HASH_FOREACH_END();

	zend_hash_clean(Z_ARRVAL(promise->waiters));

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(promise->on_settle), listener_zv) {
		if (zend_is_callable(listener_zv, 0, NULL)) {
			zval args[1], ret;
			zval promise_zv;
			ZVAL_OBJ(&promise_zv, &promise->std);
			ZVAL_COPY(&args[0], &promise_zv);
			raidkon_async_call_user(listener_zv, &ret, 1, args);
			zval_ptr_dtor(&args[0]);
			zval_ptr_dtor(&ret);
		}
	} ZEND_HASH_FOREACH_END();

	zend_hash_clean(Z_ARRVAL(promise->on_settle));
}

void raidkon_promise_resolve_obj(zend_object *obj, zval *value)
{
	raidkon_promise_settle(raidkon_promise_from_obj(obj), 1, value);
}

void raidkon_promise_reject_obj(zend_object *obj, zval *reason)
{
	raidkon_promise_settle(raidkon_promise_from_obj(obj), 0, reason);
}

void raidkon_promise_ensure_settled(zend_object *obj)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(obj);

	if (!promise->pending) {
		return;
	}

	if (zend_hash_str_exists(EG(function_table), "__st_wire_promise_settle", sizeof("__st_wire_promise_settle") - 1)) {
		zval func, arg, ret;
		ZVAL_STRING(&func, "__st_wire_promise_settle");
		zval promise_zv;
		ZVAL_OBJ(&promise_zv, obj);
		ZVAL_COPY(&arg, &promise_zv);
		call_user_function(EG(function_table), NULL, &func, &ret, 1, &arg);
		zval_ptr_dtor(&arg);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&func);
	}
}

static void raidkon_promise_start_executor(zend_object *promise_obj, zval *executor)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(promise_obj);
	zval fiber_zv, closure, ret;
	zend_function *fn;

	ZVAL_COPY(&promise->ctor_executor, executor);

	fn = (zend_function *)zend_hash_str_find_ptr(EG(function_table), "raidkon_promise_fiber_entry", sizeof("raidkon_promise_fiber_entry") - 1);
	if (!fn) {
		zend_throw_exception(zend_ce_exception, "async fiber entry is not registered", 0);
		return;
	}

	{
		zval this_zv;
		ZVAL_OBJ(&this_zv, promise_obj);
		/* Fiber вызывает closure без $this — Promise нужно привязать явно. */
		zend_create_closure(&closure, fn, raidkon_polyfill_promise_ce, raidkon_polyfill_promise_ce, &this_zv);
	}

	object_init_ex(&fiber_zv, zend_ce_fiber);
	zend_call_known_instance_method(zend_ce_fiber->constructor, Z_OBJ(fiber_zv), &ret, 1, &closure);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&closure);

	raidkon_event_loop_schedule(Z_OBJ(fiber_zv));
	raidkon_event_loop_pump();
	zval_ptr_dtor(&fiber_zv);
}

void raidkon_promise_observe(zend_object *promise_obj, zval *listener)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(promise_obj);

	if (!promise->pending) {
		if (zend_is_callable(listener, 0, NULL)) {
			zval args[1], ret, promise_zv;
			ZVAL_OBJ(&promise_zv, promise_obj);
			ZVAL_COPY(&args[0], &promise_zv);
			raidkon_async_call_user(listener, &ret, 1, args);
			zval_ptr_dtor(&args[0]);
			zval_ptr_dtor(&ret);
		}
		return;
	}

	if (!instanceof_function(promise_obj->ce, raidkon_polyfill_promise_ce)) {
		zend_throw_exception(zend_ce_value_error, "polyfill async supports only polyfill Promise instances", 0);
		return;
	}

	Z_TRY_ADDREF_P(listener);
	add_next_index_zval(&promise->on_settle, listener);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_promise_ctor, 0, 0, 1)
	ZEND_ARG_INFO(0, executor)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_is_pending, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_is_fulfilled, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_is_rejected, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_data, 0, 0, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_error, 0, 0, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_resolve, 0, 0, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_MIXED, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_reject, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, reason, Throwable, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_suspend, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, fiber, Fiber, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_promise_on_settled, 0, 1, IS_VOID, 0)
	ZEND_ARG_INFO(0, listener)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_promise_deferred, 0, 1, Promise, 0)
	ZEND_ARG_INFO(0, init)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_promise_resolved, 0, 0, Promise, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_MIXED, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_promise_all, 0, 1, Promise, 0)
	ZEND_ARG_ARRAY_INFO(0, promises, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Promise, __construct)
{
	zval *executor;
	zval resolve, reject, args[2], ret;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(executor)
	ZEND_PARSE_PARAMETERS_END();

	/* Как deferred(): executor запускается сразу, без Fiber/$this. */
	obj = Z_OBJ_P(ZEND_THIS);
	raidkon_async_array_callable(&resolve, obj, "resolve");
	raidkon_async_array_callable(&reject, obj, "reject");
	ZVAL_COPY(&args[0], &resolve);
	ZVAL_COPY(&args[1], &reject);
	raidkon_async_call_user(executor, &ret, 2, args);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	zval_ptr_dtor(&resolve);
	zval_ptr_dtor(&reject);
	zval_ptr_dtor(&ret);
}

PHP_METHOD(Promise, isPending)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(Z_OBJ_P(ZEND_THIS));
	ZEND_PARSE_PARAMETERS_NONE();
	RETURN_BOOL(promise->pending);
}

PHP_METHOD(Promise, isFulfilled)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(Z_OBJ_P(ZEND_THIS));
	ZEND_PARSE_PARAMETERS_NONE();
	RETURN_BOOL(!promise->pending && promise->fulfilled);
}

PHP_METHOD(Promise, isRejected)
{
	raidkon_promise_obj *promise = raidkon_promise_from_obj(Z_OBJ_P(ZEND_THIS));
	ZEND_PARSE_PARAMETERS_NONE();
	RETURN_BOOL(!promise->pending && !promise->fulfilled);
}

PHP_METHOD(Promise, data)
{
	zend_object *obj = Z_OBJ_P(ZEND_THIS);
	raidkon_promise_obj *promise = raidkon_promise_from_obj(obj);

	ZEND_PARSE_PARAMETERS_NONE();
	raidkon_promise_ensure_settled(obj);

	if (!promise->fulfilled) {
		zend_throw_exception(zend_ce_exception, "promise is not fulfilled", 0);
		RETURN_THROWS();
	}

	RETURN_COPY(&promise->value);
}

PHP_METHOD(Promise, error)
{
	zend_object *obj = Z_OBJ_P(ZEND_THIS);
	raidkon_promise_obj *promise = raidkon_promise_from_obj(obj);

	ZEND_PARSE_PARAMETERS_NONE();
	raidkon_promise_ensure_settled(obj);

	if (promise->fulfilled) {
		zend_throw_exception(zend_ce_exception, "promise is not rejected", 0);
		RETURN_THROWS();
	}

	if (Z_TYPE(promise->reason) == IS_OBJECT) {
		RETURN_COPY(&promise->reason);
	}

	zend_throw_exception(zend_ce_exception, "promise rejected without reason", 0);
	RETURN_THROWS();
}

PHP_METHOD(Promise, resolve)
{
	zval *value = NULL;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(value)
	ZEND_PARSE_PARAMETERS_END();

	if (!value) {
		zval null;
		ZVAL_NULL(&null);
		raidkon_promise_resolve_obj(Z_OBJ_P(ZEND_THIS), &null);
	} else {
		raidkon_promise_resolve_obj(Z_OBJ_P(ZEND_THIS), value);
	}
}

PHP_METHOD(Promise, reject)
{
	zval *reason;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(reason, zend_ce_throwable)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_promise_reject_obj(Z_OBJ_P(ZEND_THIS), reason);
}

PHP_METHOD(Promise, suspend)
{
	zval *fiber_zv;
	raidkon_promise_obj *promise = raidkon_promise_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(fiber_zv, zend_ce_fiber)
	ZEND_PARSE_PARAMETERS_END();

	Z_TRY_ADDREF_P(fiber_zv);
	add_next_index_zval(&promise->waiters, fiber_zv);
}

PHP_METHOD(Promise, onSettled)
{
	zval *listener;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(listener)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_promise_observe(Z_OBJ_P(ZEND_THIS), listener);
}

PHP_METHOD(Promise, deferred)
{
	zval *init;
	zend_object *obj;
	zval resolve, reject, args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(init)
	ZEND_PARSE_PARAMETERS_END();

	obj = raidkon_promise_create_pending();
	raidkon_async_array_callable(&resolve, obj, "resolve");
	raidkon_async_array_callable(&reject, obj, "reject");
	ZVAL_COPY(&args[0], &resolve);
	ZVAL_COPY(&args[1], &reject);
	raidkon_async_call_user(init, &ret, 2, args);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	zval_ptr_dtor(&resolve);
	zval_ptr_dtor(&reject);
	zval_ptr_dtor(&ret);

	RETURN_OBJ(obj);
}

PHP_METHOD(Promise, resolved)
{
	zval *value = NULL;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(value)
	ZEND_PARSE_PARAMETERS_END();

	obj = raidkon_promise_create_pending();
	if (!value) {
		zval null;
		ZVAL_NULL(&null);
		raidkon_promise_resolve_obj(obj, &null);
	} else {
		raidkon_promise_resolve_obj(obj, value);
	}

	RETURN_OBJ(obj);
}

static zend_object *raidkon_promise_combinator_all(HashTable *promises)
{
	return raidkon_promise_static_all(promises);
}

PHP_METHOD(Promise, all)
{
	HashTable *promises;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_HT(promises)
	ZEND_PARSE_PARAMETERS_END();

	obj = raidkon_promise_static_all(promises);
	RETURN_OBJ(obj);
}

PHP_METHOD(Promise, any)
{
	HashTable *promises;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_HT(promises)
	ZEND_PARSE_PARAMETERS_END();

	obj = raidkon_promise_static_any(promises);
	if (!obj) {
		RETURN_THROWS();
	}
	RETURN_OBJ(obj);
}

PHP_METHOD(Promise, allSettled)
{
	HashTable *promises;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_HT(promises)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_OBJ(raidkon_promise_static_all_settled(promises));
}

PHP_METHOD(Promise, race)
{
	HashTable *promises;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_HT(promises)
	ZEND_PARSE_PARAMETERS_END();

	obj = raidkon_promise_static_race(promises);
	if (!obj) {
		RETURN_THROWS();
	}
	RETURN_OBJ(obj);
}

static const zend_function_entry raidkon_promise_methods[] = {
	PHP_ME(Promise, __construct, arginfo_raidkon_promise_ctor, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, isPending, arginfo_raidkon_promise_is_pending, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, isFulfilled, arginfo_raidkon_promise_is_fulfilled, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, isRejected, arginfo_raidkon_promise_is_rejected, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, data, arginfo_raidkon_promise_data, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, error, arginfo_raidkon_promise_error, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, resolve, arginfo_raidkon_promise_resolve, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, reject, arginfo_raidkon_promise_reject, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, suspend, arginfo_raidkon_promise_suspend, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, onSettled, arginfo_raidkon_promise_on_settled, ZEND_ACC_PUBLIC)
	PHP_ME(Promise, deferred, arginfo_raidkon_promise_deferred, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Promise, resolved, arginfo_raidkon_promise_resolved, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Promise, all, arginfo_raidkon_promise_all, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Promise, any, arginfo_raidkon_promise_all, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Promise, allSettled, arginfo_raidkon_promise_all, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Promise, race, arginfo_raidkon_promise_all, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_async_promise_class_minit(void)
{
	zend_class_entry ce;

	memcpy(&raidkon_promise_object_handlers, &std_object_handlers, sizeof(zend_object_handlers));
	raidkon_promise_object_handlers.free_obj = raidkon_promise_free_object;
	raidkon_promise_object_handlers.get_gc = raidkon_promise_get_gc;
	raidkon_promise_object_handlers.offset = XtOffsetOf(raidkon_promise_obj, std);

	INIT_CLASS_ENTRY(ce, RAIDKON_ASYNC_POLYFILL_NS "\\Promise", raidkon_promise_methods);
	raidkon_polyfill_promise_ce = zend_register_internal_class(&ce);
	raidkon_polyfill_promise_ce->create_object = raidkon_promise_create_object;
	zend_class_implements(raidkon_polyfill_promise_ce, 1, raidkon_async_promise_interface_ce);
}
