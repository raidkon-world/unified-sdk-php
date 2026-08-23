#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "async_internal.h"

zend_class_entry *raidkon_async_promise_settled_result_ce;

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_async_promise_settled_result_ctor, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, status, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_MIXED, 1)
	ZEND_ARG_TYPE_INFO(0, reason, IS_OBJECT, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(PromiseSettledResult, __construct)
{
	zend_string *status;
	zval *value = NULL;
	zval *reason = NULL;
	zend_object *obj = Z_OBJ_P(ZEND_THIS);

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_STR(status)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(value)
		Z_PARAM_OBJECT(reason)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_str(obj->ce, obj, "status", sizeof("status") - 1, status);
	if (value) {
		zend_update_property(obj->ce, obj, "value", sizeof("value") - 1, value);
	} else {
		zval null;
		ZVAL_NULL(&null);
		zend_update_property(obj->ce, obj, "value", sizeof("value") - 1, &null);
	}
	if (reason) {
		zend_update_property(obj->ce, obj, "reason", sizeof("reason") - 1, reason);
	} else {
		zval null;
		ZVAL_NULL(&null);
		zend_update_property(obj->ce, obj, "reason", sizeof("reason") - 1, &null);
	}
}

static const zend_function_entry raidkon_async_promise_settled_result_methods[] = {
	PHP_ME(PromiseSettledResult, __construct, arginfo_raidkon_async_promise_settled_result_ctor, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_async_promise_settled_result_minit(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_ASYNC_NS "\\PromiseSettledResult", raidkon_async_promise_settled_result_methods);
	raidkon_async_promise_settled_result_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	zend_declare_property_null(raidkon_async_promise_settled_result_ce, "status", sizeof("status") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_async_promise_settled_result_ce, "value", sizeof("value") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_async_promise_settled_result_ce, "reason", sizeof("reason") - 1, ZEND_ACC_PUBLIC);
}
