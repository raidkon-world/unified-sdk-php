#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "async_internal.h"

static const zend_function_entry raidkon_async_internal_functions[] = {
	ZEND_NAMED_FE(raidkon_promise_fiber_entry, raidkon_promise_fiber_entry, arginfo_raidkon_no_params)
	ZEND_FE_END
};

void raidkon_promise_fiber_entry(INTERNAL_FUNCTION_PARAMETERS)
{
	zend_object *promise_obj;
	raidkon_promise_obj *promise;
	zval resolve, reject, args[2], ret;

	if (Z_TYPE_P(ZEND_THIS) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(ZEND_THIS), raidkon_polyfill_promise_ce)) {
		return;
	}

	promise_obj = Z_OBJ_P(ZEND_THIS);
	promise = raidkon_promise_from_obj(promise_obj);

	if (Z_TYPE(promise->ctor_executor) == IS_UNDEF) {
		return;
	}

	raidkon_async_array_callable(&resolve, promise_obj, "resolve");
	raidkon_async_array_callable(&reject, promise_obj, "reject");
	ZVAL_COPY(&args[0], &resolve);
	ZVAL_COPY(&args[1], &reject);

	zend_try {
		raidkon_async_call_user(&promise->ctor_executor, &ret, 2, args);
		zval_ptr_dtor(&ret);
	} zend_catch {
		zval ex;
		ZVAL_OBJ(&ex, EG(exception));
		Z_ADDREF(ex);
		zend_clear_exception();
		raidkon_promise_reject_obj(promise_obj, &ex);
		zval_ptr_dtor(&ex);
	} zend_end_try();

	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	zval_ptr_dtor(&resolve);
	zval_ptr_dtor(&reject);
	zval_ptr_dtor(&promise->ctor_executor);
	ZVAL_UNDEF(&promise->ctor_executor);
}

void raidkon_unified_async_minit(int module_number, int module_type)
{
	raidkon_async_exceptions_minit();
	raidkon_async_interfaces_minit();
	raidkon_async_promise_settled_result_minit();
	raidkon_async_event_loop_minit();
	raidkon_async_promise_class_minit();
	raidkon_async_call_promise_minit();
	raidkon_async_combinators_minit(module_type);
	raidkon_async_funcs_minit(module_type);
	raidkon_async_wire_minit(module_type);
	zend_register_functions(NULL, raidkon_async_internal_functions, NULL, module_type);
	(void) module_number;
}

void raidkon_async_rinit(void)
{
	raidkon_async_event_loop_rinit();
}

void raidkon_async_rshutdown(void)
{
	raidkon_async_rshutdown_drain();
	raidkon_async_event_loop_rshutdown();
}
