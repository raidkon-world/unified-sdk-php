#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "../raidkon_php_compat.h"
#include "Zend/zend_exceptions.h"
#include "ext/spl/spl_exceptions.h"
#include "http.h"
#include "fetch.h"
#include "transport.h"
#include "../async/async_internal.h"

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_http_fetch, 0, 1, IS_OBJECT, 0)
	ZEND_ARG_INFO(0, input)
	ZEND_ARG_OBJ_INFO(0, options, InitOptions, 1)
ZEND_END_ARG_INFO()

static zend_object *raidkon_http_request_from_url(zend_string *url, zend_object *options)
{
	zval obj_zv, url_zv, options_zv, ctor_ret;

	object_init_ex(&obj_zv, raidkon_http_request_ce);
	/* url принадлежит вызывающему (fetch получил его как аргумент), поэтому
	 * zval обязан держать собственную ссылку: ниже zval_ptr_dtor(&url_zv)
	 * освобождает её. С ZVAL_STR() dtor уменьшал чужой refcount, и
	 * динамическая (не интернированная) строка освобождалась, пока Request
	 * продолжал на неё ссылаться, — затем zend_mm_heap corrupted. */
	ZVAL_STR_COPY(&url_zv, url);

	if (options) {
		/* Временный InitOptions из fetch($url, new InitOptions()) нельзя отпускать здесь. */
		ZVAL_OBJ_COPY(&options_zv, options);
	} else {
		object_init_ex(&options_zv, raidkon_http_init_options_ce);
		raidkon_zend_call_method_with_0_params(
			Z_OBJ(options_zv),
			raidkon_http_init_options_ce,
			NULL,
			"__construct",
			&ctor_ret
		);
		zval_ptr_dtor(&ctor_ret);
	}

	raidkon_zend_call_method_with_2_params(
		Z_OBJ(obj_zv),
		raidkon_http_request_ce,
		NULL,
		"__construct",
		&ctor_ret,
		&url_zv,
		&options_zv
	);
	zval_ptr_dtor(&ctor_ret);
	zval_ptr_dtor(&url_zv);
	zval_ptr_dtor(&options_zv);

	return Z_OBJ(obj_zv);
}

PHP_FUNCTION(fetch)
{
	zval *input;
	zend_object *options = NULL;
	zend_object *request_obj;
	zend_object *promise;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(input)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(options, raidkon_http_init_options_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(input) == IS_OBJECT && instanceof_function(Z_OBJCE_P(input), raidkon_http_request_ce)) {
		if (options != NULL) {
			zend_throw_exception(
				spl_ce_InvalidArgumentException,
				"options must not be passed when input is Request",
				0
			);
			RETURN_THROWS();
		}
		request_obj = Z_OBJ_P(input);
	} else if (Z_TYPE_P(input) == IS_STRING) {
		request_obj = raidkon_http_request_from_url(Z_STR_P(input), options);
	} else {
		zend_argument_type_error(1, "must be of type string|Request, %s given", zend_zval_value_name(input));
		RETURN_THROWS();
	}

	promise = raidkon_http_transport_fetch(request_obj);
	if (Z_TYPE_P(input) == IS_STRING) {
		OBJ_RELEASE(request_obj);
	}

	RETURN_OBJ(promise);
}

static const zend_function_entry raidkon_unified_http_functions[] = {
	ZEND_NS_FENTRY("raidkon\\unified\\http", fetch, zif_fetch, arginfo_raidkon_unified_http_fetch, 0)
	ZEND_FE_END
};

void raidkon_unified_http_fetch_minit(void)
{
	zend_register_functions(NULL, raidkon_unified_http_functions, NULL, MODULE_PERSISTENT);
}

void raidkon_unified_http_fetch_mshutdown(void)
{
	zend_unregister_functions(raidkon_unified_http_functions, -1, NULL);
}
