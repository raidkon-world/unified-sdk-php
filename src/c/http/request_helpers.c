#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "../raidkon_php_compat.h"
#include "ext/standard/php_string.h"
#include "http.h"
#include "http_internal.h"

static void raidkon_http_request_read_options(zend_object *request, zval *options)
{
	zend_read_property(raidkon_http_request_ce, request, "options", sizeof("options") - 1, 1, options);
}

zend_string *raidkon_http_request_read_url(zend_object *request)
{
	zval url;

	zend_read_property(raidkon_http_request_ce, request, "url", sizeof("url") - 1, 1, &url);
	if (Z_TYPE(url) != IS_STRING) {
		return ZSTR_EMPTY_ALLOC();
	}

	return Z_STR(url);
}

zend_string *raidkon_http_request_read_method(zend_object *request)
{
	zval options, method;

	raidkon_http_request_read_options(request, &options);
	zend_read_property(raidkon_http_init_options_ce, Z_OBJ(options), "method", sizeof("method") - 1, 1, &method);
	if (Z_TYPE(method) != IS_STRING) {
		return ZSTR_INIT_LITERAL("GET", 0);
	}

	return zend_string_toupper(Z_STR(method));
}

void raidkon_http_request_read_headers(zend_object *request, zval *headers)
{
	zval options;

	raidkon_http_request_read_options(request, &options);
	zend_read_property(raidkon_http_init_options_ce, Z_OBJ(options), "headers", sizeof("headers") - 1, 1, headers);
}

void raidkon_http_request_read_body(zend_object *request, zval *body)
{
	zval options;

	raidkon_http_request_read_options(request, &options);
	zend_read_property(raidkon_http_init_options_ce, Z_OBJ(options), "body", sizeof("body") - 1, 1, body);
}

void raidkon_http_request_read_signal(zend_object *request, zval *signal)
{
	zval options;

	raidkon_http_request_read_options(request, &options);
	zend_read_property(raidkon_http_init_options_ce, Z_OBJ(options), "signal", sizeof("signal") - 1, 1, signal);
}

zend_object *raidkon_http_response_create(zend_long status, zval *headers, zend_string *body)
{
	zval obj_zv, status_zv, headers_zv, body_zv, ctor_ret;

	object_init_ex(&obj_zv, raidkon_http_response_ce);
	ZVAL_LONG(&status_zv, status);
	if (Z_TYPE_P(headers) == IS_ARRAY) {
		ZVAL_COPY(&headers_zv, headers);
	} else {
		array_init(&headers_zv);
	}
	ZVAL_STR(&body_zv, body);

	raidkon_zend_call_method_with_3_params(
		Z_OBJ(obj_zv),
		raidkon_http_response_ce,
		NULL,
		"__construct",
		&ctor_ret,
		&status_zv,
		&headers_zv,
		&body_zv
	);
	zval_ptr_dtor(&ctor_ret);
	zval_ptr_dtor(&status_zv);
	zval_ptr_dtor(&headers_zv);
	zval_ptr_dtor(&body_zv);

	return Z_OBJ(obj_zv);
}
