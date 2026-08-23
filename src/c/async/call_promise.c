#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "async_internal.h"

zend_class_entry *raidkon_polyfill_call_promise_ce;

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_call_promise_cancel, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(CallPromise, cancel)
{
	ZEND_PARSE_PARAMETERS_NONE();

	if (zend_hash_str_exists(EG(function_table), "__st_call_promise_cancel", sizeof("__st_call_promise_cancel") - 1)) {
		zval func, arg, ret, promise_zv;
		ZVAL_STRING(&func, "__st_call_promise_cancel");
		ZVAL_OBJ(&promise_zv, Z_OBJ_P(ZEND_THIS));
		ZVAL_COPY(&arg, &promise_zv);
		call_user_function(EG(function_table), NULL, &func, &ret, 1, &arg);
		zval_ptr_dtor(&arg);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&func);
	}
}

static const zend_function_entry raidkon_call_promise_methods[] = {
	PHP_ME(CallPromise, cancel, arginfo_raidkon_call_promise_cancel, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_async_call_promise_minit(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_ASYNC_POLYFILL_NS "\\CallPromise", raidkon_call_promise_methods);
	raidkon_polyfill_call_promise_ce = zend_register_internal_class_ex(&ce, raidkon_polyfill_promise_ce);
	zend_class_implements(raidkon_polyfill_call_promise_ce, 1, raidkon_async_call_promise_interface_ce);
}
