#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "../raidkon_php_compat.h"
#include "ext/standard/php_string.h"
#include "http.h"
#include "http_internal.h"

static zval *raidkon_http_request_read_options(zend_object *request, zval *rv)
{
	return raidkon_http_read_prop(
		raidkon_http_request_ce,
		request,
		"options",
		sizeof("options") - 1,
		rv
	);
}

static zval *raidkon_http_options_read_prop(
	zend_object *request,
	const char *name,
	size_t name_len,
	zval *options_rv,
	zval *prop_rv
)
{
	zval *options = raidkon_http_request_read_options(request, options_rv);

	if (Z_TYPE_P(options) != IS_OBJECT) {
		ZVAL_NULL(prop_rv);
		return prop_rv;
	}

	return raidkon_http_read_prop(
		raidkon_http_init_options_ce,
		Z_OBJ_P(options),
		name,
		name_len,
		prop_rv
	);
}

zend_string *raidkon_http_request_read_url(zend_object *request)
{
	zval rv;
	zval *url = raidkon_http_read_prop(
		raidkon_http_request_ce,
		request,
		"url",
		sizeof("url") - 1,
		&rv
	);

	if (Z_TYPE_P(url) != IS_STRING) {
		return ZSTR_EMPTY_ALLOC();
	}

	return Z_STR_P(url);
}

zend_string *raidkon_http_request_read_method(zend_object *request)
{
	zval options_rv, method_rv;
	zval *method = raidkon_http_options_read_prop(
		request,
		"method",
		sizeof("method") - 1,
		&options_rv,
		&method_rv
	);

	if (Z_TYPE_P(method) != IS_STRING) {
		return ZSTR_INIT_LITERAL("GET", 0);
	}

	return zend_string_toupper(Z_STR_P(method));
}

void raidkon_http_request_read_headers(zend_object *request, zval *headers)
{
	zval options_rv, headers_rv;
	zval *value = raidkon_http_options_read_prop(
		request,
		"headers",
		sizeof("headers") - 1,
		&options_rv,
		&headers_rv
	);

	ZVAL_COPY(headers, value);
}

void raidkon_http_request_read_body(zend_object *request, zval *body)
{
	zval options_rv, body_rv;
	zval *value = raidkon_http_options_read_prop(
		request,
		"body",
		sizeof("body") - 1,
		&options_rv,
		&body_rv
	);

	ZVAL_COPY(body, value);
}

void raidkon_http_request_read_signal(zend_object *request, zval *signal)
{
	zval options_rv, signal_rv;
	zval *value = raidkon_http_options_read_prop(
		request,
		"signal",
		sizeof("signal") - 1,
		&options_rv,
		&signal_rv
	);

	ZVAL_COPY(signal, value);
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
	/* poll владеет исходной строкой и освободит её после create. */
	ZVAL_STR_COPY(&body_zv, body);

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
