#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "async_internal.h"

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_sleep, 0, 1, IS_OBJECT, 0)
	ZEND_ARG_TYPE_INFO(0, ms, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_timeout, 0, 1, IS_OBJECT, 0)
	ZEND_ARG_OBJ_INFO(0, promise, raidkon\\unified\\async\\interfaces\\PromiseInterface, 0)
	ZEND_ARG_TYPE_INFO(0, timeoutMs, IS_LONG, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_async_fn, 0, 1, IS_VOID, 0)
	ZEND_ARG_INFO(0, fn)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_run, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_await, 0, 1, IS_MIXED, 0)
	ZEND_ARG_OBJ_INFO(0, promise, raidkon\\unified\\async\\interfaces\\PromiseInterface, 0)
ZEND_END_ARG_INFO()

static void raidkon_async_timeout_fire(INTERNAL_FUNCTION_PARAMETERS)
{
	zend_object *promise_obj;
	zval ex;

	if (Z_TYPE_P(ZEND_THIS) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(ZEND_THIS), raidkon_polyfill_promise_ce)) {
		return;
	}
	promise_obj = Z_OBJ_P(ZEND_THIS);

	object_init_ex(&ex, raidkon_async_timeout_exception_ce);
	zend_update_property_string(
		raidkon_async_timeout_exception_ce,
		Z_OBJ(ex),
		"message",
		sizeof("message") - 1,
		"async operation timed out"
	);
	raidkon_promise_reject_obj(promise_obj, &ex);
	zval_ptr_dtor(&ex);
}

static const zend_function_entry raidkon_async_timeout_fire_def[] = {
	ZEND_NAMED_FE(raidkon_async_timeout_fire, raidkon_async_timeout_fire, arginfo_raidkon_no_params)
	ZEND_FE_END
};

/* C-имя отличается от PHP-имени: zif_sleep конфликтует с ядром PHP
 * (ext/standard/basic_functions.c) при статической линковке libphp.a.
 * PHP-имя задаётся в ZEND_NS_FALIAS ниже: raidkon\unified\async\sleep. */
PHP_FUNCTION(raidkon_async_sleep)
{
	zend_long ms;
	zend_fiber *fiber;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(ms)
	ZEND_PARSE_PARAMETERS_END();

	if (ms < 0) {
		zend_throw_exception(zend_ce_value_error, "sleep(): ms must be >= 0", 0);
		RETURN_THROWS();
	}

	fiber = raidkon_async_fiber_current();
	if (!fiber) {
		zend_object *obj;
		zval null;

		if (ms > 0) {
			usleep((useconds_t)(ms * 1000));
		}
		obj = raidkon_promise_create_pending();
		ZVAL_NULL(&null);
		raidkon_promise_resolve_obj(obj, &null);
		RETURN_OBJ(obj);
	}

	{
		zend_object *promise = raidkon_promise_create_pending();
		zval resolve_cb;

		raidkon_async_array_callable(&resolve_cb, promise, "resolve");
		raidkon_event_loop_defer(ms, &resolve_cb);
		zval_ptr_dtor(&resolve_cb);
		RETURN_OBJ(promise);
	}
}

PHP_FUNCTION(timeout)
{
	zval *promise_zv;
	zend_long timeout_ms = 0;
	zend_function *fn;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_OBJECT(promise_zv)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(timeout_ms)
	ZEND_PARSE_PARAMETERS_END();

	if (timeout_ms <= 0) {
		RETURN_COPY(promise_zv);
	}

	if (!instanceof_function(Z_OBJCE_P(promise_zv), raidkon_polyfill_promise_ce)) {
		zend_throw_exception(zend_ce_value_error, "timeout() supports polyfill Promise instances only", 0);
		RETURN_THROWS();
	}

	{
		zend_object *timeout_promise = raidkon_promise_create_pending();
		zval closure, promises, timeout_zv;

		fn = (zend_function *)zend_hash_str_find_ptr(
			EG(function_table),
			"raidkon_async_timeout_fire",
			sizeof("raidkon_async_timeout_fire") - 1
		);
		if (!fn) {
			zend_throw_exception(zend_ce_exception, "raidkon_async_timeout_fire is not registered", 0);
			RETURN_THROWS();
		}
		{
			zval this_zv;
			ZVAL_OBJ(&this_zv, timeout_promise);
			zend_create_closure(&closure, fn, raidkon_polyfill_promise_ce, raidkon_polyfill_promise_ce, &this_zv);
		}
		raidkon_event_loop_defer(timeout_ms, &closure);
		zval_ptr_dtor(&closure);

		array_init(&promises);
		Z_TRY_ADDREF_P(promise_zv);
		add_next_index_zval(&promises, promise_zv);
		ZVAL_OBJ(&timeout_zv, timeout_promise);
		add_next_index_zval(&promises, &timeout_zv);

		{
			zend_object *race_obj = raidkon_promise_static_race(Z_ARRVAL(promises));
			zval_ptr_dtor(&promises);
			if (!race_obj) {
				RETURN_THROWS();
			}
			RETURN_OBJ(race_obj);
		}
	}
}

PHP_FUNCTION(async)
{
	zval *fn;
	zval fiber_zv, ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(fn)
	ZEND_PARSE_PARAMETERS_END();

	if (!zend_is_callable(fn, 0, NULL)) {
		zend_type_error("async() expects a callable");
		RETURN_THROWS();
	}

	object_init_ex(&fiber_zv, zend_ce_fiber);
	zend_call_known_instance_method(zend_ce_fiber->constructor, Z_OBJ(fiber_zv), &ret, 1, fn);
	zval_ptr_dtor(&ret);
	raidkon_event_loop_schedule(Z_OBJ(fiber_zv));
	raidkon_event_loop_pump();
	zval_ptr_dtor(&fiber_zv);
}

PHP_FUNCTION(run)
{
	ZEND_PARSE_PARAMETERS_NONE();
	raidkon_event_loop_run_all();
}

PHP_FUNCTION(await)
{
	zval *promise_zv;
	raidkon_promise_obj *promise;
	zend_fiber *fiber;
	zend_object *promise_obj;
	zval suspend_ret, fiber_zv;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(promise_zv, raidkon_async_promise_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!instanceof_function(Z_OBJCE_P(promise_zv), raidkon_polyfill_promise_ce)) {
		zend_throw_exception(zend_ce_value_error, "await() supports polyfill Promise instances only", 0);
		RETURN_THROWS();
	}

	promise_obj = Z_OBJ_P(promise_zv);
	promise = raidkon_promise_from_obj(promise_obj);

	if (!promise->pending) {
		if (promise->fulfilled) {
			RETURN_COPY(&promise->value);
		}
		zend_throw_exception(
			Z_OBJCE(promise->reason),
			Z_STRVAL_P(zend_read_property(Z_OBJCE(promise->reason), Z_OBJ(promise->reason), "message", sizeof("message") - 1, 1, NULL)),
			0
		);
		RETURN_THROWS();
	}

	fiber = raidkon_async_fiber_current();
	if (!fiber) {
		while (promise->pending) {
			if (!raidkon_event_loop_tick_once()) {
				raidkon_event_loop_wait_for_next_timer();
				if (!raidkon_event_loop_has_work()) {
					break;
				}
			}
		}
		if (promise->fulfilled) {
			RETURN_COPY(&promise->value);
		}
		if (Z_TYPE(promise->reason) == IS_OBJECT) {
			zend_throw_exception(Z_OBJCE(promise->reason), "await failed", 0);
		} else {
			zend_throw_exception(zend_ce_exception, "await failed", 0);
		}
		RETURN_THROWS();
	}

	ZVAL_OBJ(&fiber_zv, &fiber->std);
	zend_call_method(
		promise_obj,
		Z_OBJCE_P(promise_zv),
		NULL,
		"suspend",
		sizeof("suspend") - 1,
		&suspend_ret,
		1,
		&fiber_zv,
		NULL
	);
	zval_ptr_dtor(&suspend_ret);
	zend_fiber_suspend(fiber, NULL, return_value);

	if (promise->fulfilled) {
		RETURN_COPY(&promise->value);
	}
	if (Z_TYPE(promise->reason) == IS_OBJECT) {
		zend_throw_exception(Z_OBJCE(promise->reason), "await failed", 0);
	} else {
		zend_throw_exception(zend_ce_exception, "await failed", 0);
	}
	RETURN_THROWS();
}

static const zend_function_entry raidkon_async_functions[] = {
	ZEND_NS_FALIAS("raidkon\\unified\\async", sleep, raidkon_async_sleep, arginfo_raidkon_async_sleep)
	ZEND_NS_FALIAS("raidkon\\unified\\async", timeout, timeout, arginfo_raidkon_async_timeout)
	ZEND_FE_END
};

static const zend_function_entry raidkon_polyfill_async_functions[] = {
	ZEND_NS_FALIAS("raidkon\\unified\\polyfill\\async", async, async, arginfo_raidkon_polyfill_async_fn)
	ZEND_NS_FALIAS("raidkon\\unified\\polyfill\\async", run, run, arginfo_raidkon_polyfill_run)
	ZEND_NS_FALIAS("raidkon\\unified\\polyfill\\async", await, await, arginfo_raidkon_polyfill_await)
	ZEND_FE_END
};

void raidkon_async_funcs_minit(int module_type)
{
	zend_register_functions(NULL, raidkon_async_timeout_fire_def, NULL, module_type);
	zend_register_functions(NULL, raidkon_async_functions, NULL, module_type);
	zend_register_functions(NULL, raidkon_polyfill_async_functions, NULL, module_type);
}

void raidkon_async_rshutdown_drain(void)
{
	/* Fibers and deferred callbacks cannot run safely during RSHUTDOWN. */
}
