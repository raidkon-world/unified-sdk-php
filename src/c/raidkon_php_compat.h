#ifndef RAIDKON_PHP_COMPAT_H
#define RAIDKON_PHP_COMPAT_H

#include "Zend/zend_API.h"
#include "Zend/zend_interfaces.h"
#include <strings.h>

static inline int raidkon_zend_string_casecmp(zend_string *a, zend_string *b)
{
	if (ZSTR_LEN(a) != ZSTR_LEN(b)) {
		return ZSTR_LEN(a) < ZSTR_LEN(b) ? -1 : 1;
	}

	return strcasecmp(ZSTR_VAL(a), ZSTR_VAL(b));
}

static zend_always_inline zend_result raidkon_zend_call_method_with_0_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval)
{
	zend_string *method;
	zend_result ret;

	(void) obj_ce;
	(void) fn_proxy;

	method = zend_string_init(function_name, strlen(function_name), 0);
	ret = zend_call_method_if_exists(object, method, retval, 0, NULL);
	zend_string_release(method);

	return ret;
}

static zend_always_inline zend_result raidkon_zend_call_method_with_1_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval, zval *arg1)
{
	zval params[1];
	zend_string *method;
	zend_result ret;

	(void) obj_ce;
	(void) fn_proxy;

	ZVAL_COPY_VALUE(&params[0], arg1);
	method = zend_string_init(function_name, strlen(function_name), 0);
	ret = zend_call_method_if_exists(object, method, retval, 1, params);
	zend_string_release(method);

	return ret;
}

static zend_always_inline zend_result raidkon_zend_call_method_with_2_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval, zval *arg1, zval *arg2)
{
	zval params[2];
	zend_string *method;
	zend_result ret;

	(void) obj_ce;
	(void) fn_proxy;

	ZVAL_COPY_VALUE(&params[0], arg1);
	ZVAL_COPY_VALUE(&params[1], arg2);
	method = zend_string_init(function_name, strlen(function_name), 0);
	ret = zend_call_method_if_exists(object, method, retval, 2, params);
	zend_string_release(method);
	return ret;
}

static zend_always_inline zend_result raidkon_zend_call_method_with_3_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval, zval *arg1, zval *arg2, zval *arg3)
{
	zval params[3];
	zend_string *method;
	zend_result ret;

	(void) obj_ce;
	(void) fn_proxy;

	ZVAL_COPY_VALUE(&params[0], arg1);
	ZVAL_COPY_VALUE(&params[1], arg2);
	ZVAL_COPY_VALUE(&params[2], arg3);
	method = zend_string_init(function_name, strlen(function_name), 0);
	ret = zend_call_method_if_exists(object, method, retval, 3, params);
	zend_string_release(method);

	return ret;
}

static zend_always_inline zend_result raidkon_zend_call_method_with_4_params(
	zend_object *object, zend_class_entry *obj_ce,
	zend_function **fn_proxy, const char *function_name,
	zval *retval, zval *arg1, zval *arg2, zval *arg3, zval *arg4)
{
	zval params[4];
	zend_string *method;
	zend_result ret;

	(void) obj_ce;
	(void) fn_proxy;

	ZVAL_COPY_VALUE(&params[0], arg1);
	ZVAL_COPY_VALUE(&params[1], arg2);
	ZVAL_COPY_VALUE(&params[2], arg3);
	ZVAL_COPY_VALUE(&params[3], arg4);
	method = zend_string_init(function_name, strlen(function_name), 0);
	ret = zend_call_method_if_exists(object, method, retval, 4, params);
	zend_string_release(method);

	return ret;
}

#endif
