#ifndef RAIDKON_PHP_COMPAT_H
#define RAIDKON_PHP_COMPAT_H

#include "Zend/zend_API.h"

static zend_always_inline void raidkon_zend_call_method_with_0_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval)
{
	zend_string *method;

	(void) obj_ce;
	(void) fn_proxy;

	method = zend_string_init(function_name, strlen(function_name), 0);
	zend_call_method_if_exists(object, method, retval, 0, NULL);
	zend_string_release(method);
}

static zend_always_inline void raidkon_zend_call_method_with_2_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval, zval *arg1, zval *arg2)
{
	zval params[2];
	zend_string *method;

	(void) obj_ce;
	(void) fn_proxy;

	ZVAL_COPY_VALUE(&params[0], arg1);
	ZVAL_COPY_VALUE(&params[1], arg2);
	method = zend_string_init(function_name, strlen(function_name), 0);
	zend_call_method_if_exists(object, method, retval, 2, params);
	zend_string_release(method);
}

static zend_always_inline void raidkon_zend_call_method_with_3_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval, zval *arg1, zval *arg2, zval *arg3)
{
	zval params[3];
	zend_string *method;

	(void) obj_ce;
	(void) fn_proxy;

	ZVAL_COPY_VALUE(&params[0], arg1);
	ZVAL_COPY_VALUE(&params[1], arg2);
	ZVAL_COPY_VALUE(&params[2], arg3);
	method = zend_string_init(function_name, strlen(function_name), 0);
	zend_call_method_if_exists(object, method, retval, 3, params);
	zend_string_release(method);
}

#endif
