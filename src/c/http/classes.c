#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "ext/json/php_json.h"
#include "ext/standard/php_string.h"
#include "ext/spl/spl_exceptions.h"
#include "http.h"
#include "http_internal.h"
#include "classes.h"

#include <string.h>

typedef struct {
	zend_bool aborted;
	zval listeners;
	zend_object std;
} raidkon_http_abort_signal_object;

static zend_object_handlers raidkon_http_abort_signal_handlers;

static inline raidkon_http_abort_signal_object *raidkon_http_abort_signal_from_obj(zend_object *obj)
{
	return (raidkon_http_abort_signal_object *)((char *)obj - XtOffsetOf(raidkon_http_abort_signal_object, std));
}

static zend_object *raidkon_http_abort_signal_create(zend_class_entry *ce)
{
	raidkon_http_abort_signal_object *obj;

	obj = ecalloc(1, sizeof(raidkon_http_abort_signal_object) + zend_object_properties_size(ce));
	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	obj->aborted = 0;
	array_init(&obj->listeners);
	obj->std.handlers = &raidkon_http_abort_signal_handlers;

	return &obj->std;
}

static void raidkon_http_abort_signal_free(zend_object *obj)
{
	raidkon_http_abort_signal_object *intern = raidkon_http_abort_signal_from_obj(obj);

	zval_ptr_dtor(&intern->listeners);
	zend_object_std_dtor(obj);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_abort_signal_abort, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_abort_signal_is_aborted, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_abort_signal_on_abort, 0, 1, IS_VOID, 0)
	ZEND_ARG_INFO(0, listener)
ZEND_END_ARG_INFO()

PHP_METHOD(AbortSignal, abort)
{
	raidkon_http_abort_signal_object *intern = raidkon_http_abort_signal_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret;

	if (intern->aborted) {
		return;
	}

	intern->aborted = 1;
	{
		zval *listener_zv;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL(intern->listeners), listener_zv) {
			if (call_user_function(EG(function_table), NULL, listener_zv, &ret, 0, NULL) == SUCCESS) {
				zval_ptr_dtor(&ret);
			}
		} ZEND_HASH_FOREACH_END();
	}
	zend_hash_clean(Z_ARRVAL(intern->listeners));
}

PHP_METHOD(AbortSignal, isAborted)
{
	raidkon_http_abort_signal_object *intern = raidkon_http_abort_signal_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(intern->aborted);
}

PHP_METHOD(AbortSignal, onAbort)
{
	zval *listener;
	raidkon_http_abort_signal_object *intern = raidkon_http_abort_signal_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(listener)
	ZEND_PARSE_PARAMETERS_END();

	if (!zend_is_callable(listener, 0, NULL)) {
		zend_argument_type_error(1, "must be of type callable");
		RETURN_THROWS();
	}

	if (intern->aborted) {
		if (call_user_function(EG(function_table), NULL, listener, &ret, 0, NULL) == SUCCESS) {
			zval_ptr_dtor(&ret);
		}
		return;
	}

	add_next_index_zval(&intern->listeners, listener);
	Z_ADDREF_P(listener);
}

static const zend_function_entry raidkon_http_abort_signal_methods[] = {
	PHP_ME(AbortSignal, abort, arginfo_raidkon_http_abort_signal_abort, ZEND_ACC_PUBLIC)
	PHP_ME(AbortSignal, isAborted, arginfo_raidkon_http_abort_signal_is_aborted, ZEND_ACC_PUBLIC)
	PHP_ME(AbortSignal, onAbort, arginfo_raidkon_http_abort_signal_on_abort, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_http_init_options_construct, 0, 0, 4)
	ZEND_ARG_TYPE_INFO(0, method, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, headers, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, body, IS_STRING, 1)
	ZEND_ARG_OBJ_INFO(0, signal, AbortSignal, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(InitOptions, __construct)
{
	zend_string *method = NULL;
	HashTable *headers = NULL;
	zend_string *body = NULL;
	zend_object *signal = NULL;
	zval method_zv, headers_zv, body_zv, signal_zv;

	ZEND_PARSE_PARAMETERS_START(0, 4)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(method)
		Z_PARAM_ARRAY_HT_OR_NULL(headers)
		Z_PARAM_STR_OR_NULL(body)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(signal, raidkon_http_abort_signal_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!method) {
		method = ZSTR_INIT_LITERAL("GET", 0);
		ZVAL_STR(&method_zv, method);
		zend_update_property(raidkon_http_init_options_ce, Z_OBJ_P(ZEND_THIS), "method", sizeof("method") - 1, &method_zv);
		zend_string_release(method);
	} else {
		ZVAL_STR(&method_zv, method);
		zend_update_property(raidkon_http_init_options_ce, Z_OBJ_P(ZEND_THIS), "method", sizeof("method") - 1, &method_zv);
	}

	raidkon_http_zval_array_dup(&headers_zv, headers);
	zend_update_property(raidkon_http_init_options_ce, Z_OBJ_P(ZEND_THIS), "headers", sizeof("headers") - 1, &headers_zv);
	zval_ptr_dtor(&headers_zv);

	if (body) {
		ZVAL_STR(&body_zv, body);
	} else {
		ZVAL_NULL(&body_zv);
	}
	zend_update_property(raidkon_http_init_options_ce, Z_OBJ_P(ZEND_THIS), "body", sizeof("body") - 1, &body_zv);

	if (signal) {
		ZVAL_OBJ(&signal_zv, signal);
	} else {
		ZVAL_NULL(&signal_zv);
	}
	zend_update_property(raidkon_http_init_options_ce, Z_OBJ_P(ZEND_THIS), "signal", sizeof("signal") - 1, &signal_zv);
}

static const zend_function_entry raidkon_http_init_options_methods[] = {
	PHP_ME(InitOptions, __construct, arginfo_raidkon_http_init_options_construct, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_http_request_construct, 0, 0, 2)
	ZEND_ARG_TYPE_INFO(0, url, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, options, InitOptions, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_request_url, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_request_method, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_request_headers, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_request_body, 0, 0, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_http_request_signal, 0, 0, AbortSignal, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_http_request_options, 0, 0, InitOptions, 0)
ZEND_END_ARG_INFO()

static zval *raidkon_http_request_read_options(zend_object *obj, zval *rv)
{
	return raidkon_http_read_prop(
		raidkon_http_request_ce,
		obj,
		"options",
		sizeof("options") - 1,
		rv
	);
}

static zval *raidkon_http_request_options_prop(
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

PHP_METHOD(Request, __construct)
{
	zend_string *url;
	zend_object *options = NULL;
	zval url_zv, options_zv;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(url)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJ_OF_CLASS(options, raidkon_http_init_options_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (ZSTR_LEN(url) == 0) {
		zend_throw_exception(spl_ce_InvalidArgumentException, "Request url must not be empty", 0);
		RETURN_THROWS();
	}

	ZVAL_STR(&url_zv, url);
	zend_update_property(raidkon_http_request_ce, Z_OBJ_P(ZEND_THIS), "url", sizeof("url") - 1, &url_zv);

	if (!options) {
		object_init_ex(&options_zv, raidkon_http_init_options_ce);
		zend_call_method_with_0_params(
			Z_OBJ(options_zv),
			raidkon_http_init_options_ce,
			NULL,
			"__construct",
			NULL
		);
		zend_update_property(raidkon_http_request_ce, Z_OBJ_P(ZEND_THIS), "options", sizeof("options") - 1, &options_zv);
		zval_ptr_dtor(&options_zv);
	} else {
		ZVAL_OBJ(&options_zv, options);
		zend_update_property(raidkon_http_request_ce, Z_OBJ_P(ZEND_THIS), "options", sizeof("options") - 1, &options_zv);
	}
}

PHP_METHOD(Request, url)
{
	zval rv;
	zval *url = raidkon_http_read_prop(
		raidkon_http_request_ce,
		Z_OBJ_P(ZEND_THIS),
		"url",
		sizeof("url") - 1,
		&rv
	);

	RETURN_COPY(url);
}

PHP_METHOD(Request, method)
{
	zval options_rv, method_rv;
	zval *method = raidkon_http_request_options_prop(
		Z_OBJ_P(ZEND_THIS),
		"method",
		sizeof("method") - 1,
		&options_rv,
		&method_rv
	);

	if (Z_TYPE_P(method) != IS_STRING) {
		RETURN_STRING("GET");
	}
	RETURN_STR(zend_string_toupper(Z_STR_P(method)));
}

PHP_METHOD(Request, headers)
{
	zval options_rv, headers_rv;
	zval *headers = raidkon_http_request_options_prop(
		Z_OBJ_P(ZEND_THIS),
		"headers",
		sizeof("headers") - 1,
		&options_rv,
		&headers_rv
	);

	RETURN_COPY(headers);
}

PHP_METHOD(Request, body)
{
	zval options_rv, body_rv;
	zval *body = raidkon_http_request_options_prop(
		Z_OBJ_P(ZEND_THIS),
		"body",
		sizeof("body") - 1,
		&options_rv,
		&body_rv
	);

	RETURN_COPY(body);
}

PHP_METHOD(Request, signal)
{
	zval options_rv, signal_rv;
	zval *signal = raidkon_http_request_options_prop(
		Z_OBJ_P(ZEND_THIS),
		"signal",
		sizeof("signal") - 1,
		&options_rv,
		&signal_rv
	);

	RETURN_COPY(signal);
}

PHP_METHOD(Request, options)
{
	zval rv;
	zval *options = raidkon_http_request_read_options(Z_OBJ_P(ZEND_THIS), &rv);

	RETURN_COPY(options);
}

static const zend_function_entry raidkon_http_request_methods[] = {
	PHP_ME(Request, __construct, arginfo_raidkon_http_request_construct, ZEND_ACC_PUBLIC)
	PHP_ME(Request, url, arginfo_raidkon_http_request_url, ZEND_ACC_PUBLIC)
	PHP_ME(Request, method, arginfo_raidkon_http_request_method, ZEND_ACC_PUBLIC)
	PHP_ME(Request, headers, arginfo_raidkon_http_request_headers, ZEND_ACC_PUBLIC)
	PHP_ME(Request, body, arginfo_raidkon_http_request_body, ZEND_ACC_PUBLIC)
	PHP_ME(Request, signal, arginfo_raidkon_http_request_signal, ZEND_ACC_PUBLIC)
	PHP_ME(Request, options, arginfo_raidkon_http_request_options, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_http_response_construct, 0, 0, 3)
	ZEND_ARG_TYPE_INFO(0, status, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, headers, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, body, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_response_status, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_response_headers, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_response_body, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_response_text, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_http_response_json, 0, 0, IS_MIXED, 0)
	ZEND_ARG_TYPE_INFO(0, assoc, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, depth, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Response, __construct)
{
	zend_long status;
	HashTable *headers;
	zend_string *body;
	zval status_zv, headers_zv, body_zv;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_LONG(status)
		Z_PARAM_ARRAY_HT(headers)
		Z_PARAM_STR(body)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&status_zv, status);
	zend_update_property(raidkon_http_response_ce, Z_OBJ_P(ZEND_THIS), "status", sizeof("status") - 1, &status_zv);

	raidkon_http_zval_array_dup(&headers_zv, headers);
	zend_update_property(raidkon_http_response_ce, Z_OBJ_P(ZEND_THIS), "headers", sizeof("headers") - 1, &headers_zv);
	zval_ptr_dtor(&headers_zv);

	ZVAL_STR(&body_zv, body);
	zend_update_property(raidkon_http_response_ce, Z_OBJ_P(ZEND_THIS), "body", sizeof("body") - 1, &body_zv);
}

PHP_METHOD(Response, status)
{
	zval rv;
	zval *status = raidkon_http_read_prop(
		raidkon_http_response_ce,
		Z_OBJ_P(ZEND_THIS),
		"status",
		sizeof("status") - 1,
		&rv
	);

	RETURN_COPY(status);
}

PHP_METHOD(Response, headers)
{
	zval rv;
	zval *headers = raidkon_http_read_prop(
		raidkon_http_response_ce,
		Z_OBJ_P(ZEND_THIS),
		"headers",
		sizeof("headers") - 1,
		&rv
	);

	RETURN_COPY(headers);
}

PHP_METHOD(Response, body)
{
	zval rv;
	zval *body = raidkon_http_read_prop(
		raidkon_http_response_ce,
		Z_OBJ_P(ZEND_THIS),
		"body",
		sizeof("body") - 1,
		&rv
	);

	RETURN_COPY(body);
}

PHP_METHOD(Response, text)
{
	zval rv;
	zval *body = raidkon_http_read_prop(
		raidkon_http_response_ce,
		Z_OBJ_P(ZEND_THIS),
		"body",
		sizeof("body") - 1,
		&rv
	);

	RETURN_COPY(body);
}

PHP_METHOD(Response, json)
{
	bool assoc = 1;
	zend_long depth = 512;
	zend_long flags = 0;
	zval rv;
	zval *body;
	zend_string *body_str;

	ZEND_PARSE_PARAMETERS_START(0, 3)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(assoc)
		Z_PARAM_LONG(depth)
		Z_PARAM_LONG(flags)
	ZEND_PARSE_PARAMETERS_END();

	body = raidkon_http_read_prop(
		raidkon_http_response_ce,
		Z_OBJ_P(ZEND_THIS),
		"body",
		sizeof("body") - 1,
		&rv
	);
	if (Z_TYPE_P(body) != IS_STRING) {
		zend_throw_exception(zend_ce_type_error, "Response body must be a string", 0);
		RETURN_THROWS();
	}

	body_str = Z_STR_P(body);
	zend_long options = flags | PHP_JSON_THROW_ON_ERROR;

	if (assoc) {
		options |= PHP_JSON_OBJECT_AS_ARRAY;
	}

	if (php_json_decode_ex(return_value, ZSTR_VAL(body_str), ZSTR_LEN(body_str), options, depth) == FAILURE) {
		RETURN_THROWS();
	}
}

static const zend_function_entry raidkon_http_response_methods[] = {
	PHP_ME(Response, __construct, arginfo_raidkon_http_response_construct, ZEND_ACC_PUBLIC)
	PHP_ME(Response, status, arginfo_raidkon_http_response_status, ZEND_ACC_PUBLIC)
	PHP_ME(Response, headers, arginfo_raidkon_http_response_headers, ZEND_ACC_PUBLIC)
	PHP_ME(Response, body, arginfo_raidkon_http_response_body, ZEND_ACC_PUBLIC)
	PHP_ME(Response, text, arginfo_raidkon_http_response_text, ZEND_ACC_PUBLIC)
	PHP_ME(Response, json, arginfo_raidkon_http_response_json, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_http_classes_minit(void)
{
	zend_class_entry ce;

	raidkon_http_abort_signal_handlers = *zend_get_std_object_handlers();
	raidkon_http_abort_signal_handlers.offset = XtOffsetOf(raidkon_http_abort_signal_object, std);
	raidkon_http_abort_signal_handlers.free_obj = raidkon_http_abort_signal_free;
	raidkon_http_abort_signal_handlers.clone_obj = NULL;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\http\\AbortSignal", raidkon_http_abort_signal_methods);
	raidkon_http_abort_signal_ce = zend_register_internal_class(&ce);
	raidkon_http_abort_signal_ce->ce_flags |= ZEND_ACC_FINAL;
	raidkon_http_abort_signal_ce->create_object = raidkon_http_abort_signal_create;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\http\\InitOptions", raidkon_http_init_options_methods);
	raidkon_http_init_options_ce = zend_register_internal_class(&ce);
	raidkon_http_init_options_ce->ce_flags |= ZEND_ACC_FINAL | ZEND_ACC_READONLY;
	zend_declare_property_string(raidkon_http_init_options_ce, "method", sizeof("method") - 1, "GET", ZEND_ACC_PUBLIC);
	zend_declare_property(raidkon_http_init_options_ce, "headers", sizeof("headers") - 1, &EG(uninitialized_zval), ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_http_init_options_ce, "body", sizeof("body") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_http_init_options_ce, "signal", sizeof("signal") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\http\\Request", raidkon_http_request_methods);
	raidkon_http_request_ce = zend_register_internal_class(&ce);
	raidkon_http_request_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_declare_property_null(raidkon_http_request_ce, "url", sizeof("url") - 1, ZEND_ACC_PRIVATE);
	zend_declare_property_null(raidkon_http_request_ce, "options", sizeof("options") - 1, ZEND_ACC_PRIVATE);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\http\\Response", raidkon_http_response_methods);
	raidkon_http_response_ce = zend_register_internal_class(&ce);
	raidkon_http_response_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_declare_property_long(raidkon_http_response_ce, "status", sizeof("status") - 1, 0, ZEND_ACC_PRIVATE);
	zend_declare_property(raidkon_http_response_ce, "headers", sizeof("headers") - 1, &EG(uninitialized_zval), ZEND_ACC_PRIVATE);
	zend_declare_property_string(raidkon_http_response_ce, "body", sizeof("body") - 1, "", ZEND_ACC_PRIVATE);
}

void raidkon_unified_http_classes_mshutdown(void)
{
}
