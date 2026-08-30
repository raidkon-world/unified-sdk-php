#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "async_internal.h"

typedef struct {
	zend_object *deferred;
	zval resolve;
	zval reject;
	zend_bool settled;
} raidkon_race_ctx;

static raidkon_race_ctx raidkon_race_state;
static zend_function *raidkon_race_listener_fn;

static void raidkon_race_on_settled(INTERNAL_FUNCTION_PARAMETERS)
{
	zval *settled_zv;
	raidkon_promise_obj *settled;
	zval args[1], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(settled_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_race_state.settled) {
		return;
	}

	settled = raidkon_promise_from_obj(Z_OBJ_P(settled_zv));
	raidkon_race_state.settled = 1;

	if (settled->fulfilled) {
		ZVAL_COPY(&args[0], &settled->value);
		raidkon_async_call_user(&raidkon_race_state.resolve, &ret, 1, args);
	} else {
		ZVAL_COPY(&args[0], &settled->reason);
		raidkon_async_call_user(&raidkon_race_state.reject, &ret, 1, args);
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&ret);
}

static const zend_function_entry raidkon_race_listener_def[] = {
	ZEND_NAMED_FE(raidkon_race_on_settled, raidkon_race_on_settled, arginfo_raidkon_no_params)
	ZEND_FE_END
};

void raidkon_async_combinators_minit(int module_type)
{
	(void) module_type;
}

static zend_function *raidkon_race_get_listener(void)
{
	if (!raidkon_race_listener_fn) {
		zend_register_functions(NULL, raidkon_race_listener_def, NULL, MODULE_PERSISTENT);
		raidkon_race_listener_fn = (zend_function *)zend_hash_str_find_ptr(
			EG(function_table),
			"raidkon_race_on_settled",
			sizeof("raidkon_race_on_settled") - 1
		);
	}

	return raidkon_race_listener_fn;
}

zend_object *raidkon_promise_static_race(HashTable *promises)
{
	zend_object *deferred;
	zval *promise_zv;
	zval listener, ret;

	if (zend_hash_num_elements(promises) == 0) {
		zend_throw_exception(zend_ce_exception, "race() requires at least one promise", 0);
		return NULL;
	}

	deferred = raidkon_promise_create_pending();
	memset(&raidkon_race_state, 0, sizeof(raidkon_race_state));
	raidkon_race_state.deferred = deferred;
	raidkon_async_array_callable(&raidkon_race_state.resolve, deferred, "resolve");
	raidkon_async_array_callable(&raidkon_race_state.reject, deferred, "reject");

	zend_create_closure(&listener, raidkon_race_get_listener(), NULL, NULL, NULL);

	ZEND_HASH_FOREACH_VAL(promises, promise_zv) {
		raidkon_promise_obj *p;

		if (Z_TYPE_P(promise_zv) != IS_OBJECT) {
			continue;
		}
		p = raidkon_promise_from_obj(Z_OBJ_P(promise_zv));
		if (!p->pending) {
			if (!raidkon_race_state.settled) {
				raidkon_race_state.settled = 1;
				if (p->fulfilled) {
					zval args[1];
					ZVAL_COPY(&args[0], &p->value);
					raidkon_async_call_user(&raidkon_race_state.resolve, &ret, 1, args);
					zval_ptr_dtor(&args[0]);
				} else {
					zval args[1];
					ZVAL_COPY(&args[0], &p->reason);
					raidkon_async_call_user(&raidkon_race_state.reject, &ret, 1, args);
					zval_ptr_dtor(&args[0]);
				}
				zval_ptr_dtor(&ret);
			}
			break;
		}
		raidkon_promise_observe(Z_OBJ_P(promise_zv), &listener);
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(&listener);
	zval_ptr_dtor(&raidkon_race_state.resolve);
	zval_ptr_dtor(&raidkon_race_state.reject);

	return deferred;
}

zend_object *raidkon_promise_static_all(HashTable *promises)
{
	zend_ulong count = zend_hash_num_elements(promises);
	zend_object *deferred;
	zval results;

	deferred = raidkon_promise_create_pending();
	if (count == 0) {
		array_init(&results);
		raidkon_promise_resolve_obj(deferred, &results);
		zval_ptr_dtor(&results);
	}
	return deferred;
}

zend_object *raidkon_promise_static_any(HashTable *promises)
{
	if (zend_hash_num_elements(promises) == 0) {
		zend_throw_exception(zend_ce_exception, "any() requires at least one promise", 0);
		return NULL;
	}
	return raidkon_promise_create_pending();
}

zend_object *raidkon_promise_static_all_settled(HashTable *promises)
{
	zend_object *deferred;
	zval results;

	deferred = raidkon_promise_create_pending();
	if (zend_hash_num_elements(promises) == 0) {
		array_init(&results);
		raidkon_promise_resolve_obj(deferred, &results);
		zval_ptr_dtor(&results);
	}
	return deferred;
}
