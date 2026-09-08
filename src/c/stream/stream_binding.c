/*
 * PHP binding: raidkon\unified\polyfill\stream\createResource().
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "main/php_streams.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "stream_internal.h"
#include "stream_ops.h"
#include "../bootstrap.h"

#include <string.h>

static void raidkon_unified_stream_try_register_endpoint_poll(zend_object *handler, php_stream *stream)
{
	zval endpoint_ret;

	if (!handler || !stream) {
		return;
	}

	if (!zend_hash_str_exists(
		&handler->ce->function_table,
		"getEmbedBridgeEndpointId",
		sizeof("getEmbedBridgeEndpointId") - 1
	)) {
		return;
	}

	zend_call_method(
		handler,
		handler->ce,
		NULL,
		"getEmbedBridgeEndpointId",
		sizeof("getEmbedBridgeEndpointId") - 1,
		&endpoint_ret,
		0,
		NULL,
		NULL
	);
	if (Z_TYPE(endpoint_ret) == IS_LONG && Z_LVAL(endpoint_ret) > 0) {
		raidkon_unified_stream_register_endpoint_poll((int) Z_LVAL(endpoint_ret), stream);
	}
	zval_ptr_dtor(&endpoint_ret);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_stream_create_resource, 0, 1, IS_RESOURCE, 0)
	ZEND_ARG_TYPE_INFO(0, stream, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_stream_create_resource)
{
	zend_object *handler;
	php_stream *stream;
	char error[512];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ(handler)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_unified_stream_validate_handler(handler, error, sizeof(error))) {
		zend_throw_error(NULL,
			"raidkon\\unified\\polyfill\\stream\\createResource(): %s",
			error);
		RETURN_THROWS();
	}

	if (raidkon_unified_resource_stream_return_cached_unified(handler, return_value)) {
		return;
	}

	raidkon_unified_stream_prepare_embed_pipe_resource(handler);

	stream = raidkon_unified_stream_create(handler);
	if (!stream) {
		zend_throw_error(NULL,
			"raidkon\\unified\\polyfill\\stream\\createResource(): failed to allocate stream");
		RETURN_THROWS();
	}

	php_stream_to_zval(stream, return_value);
	raidkon_unified_resource_stream_cache_unified(handler, return_value);
	raidkon_unified_stream_try_register_endpoint_poll(handler, stream);
	if (raidkon_unified_stream_is_embed_os_proc_pipe_stream(stream)) {
		raidkon_unified_embed_proc_pipe_register_unified(return_value, handler);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_unified_polyfill_stream_get_handler_from_resource, 0, 1, MAY_BE_OBJECT|MAY_BE_NULL)
	ZEND_ARG_TYPE_INFO(0, stream, IS_RESOURCE, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_stream_get_handler_from_resource)
{
	zval *res;
	php_stream *stream;
	zend_object *handler;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_RESOURCE(res)
	ZEND_PARSE_PARAMETERS_END();

	stream = (php_stream *) zend_fetch_resource2_ex(
		res,
		"stream",
		php_file_le_stream(),
		php_file_le_pstream()
	);
	if (!stream || !stream->ops || !stream->ops->label
		|| strcmp(stream->ops->label, "raidkon unified") != 0) {
		RETURN_NULL();
	}

	handler = raidkon_unified_stream_handler_object(stream);
	if (!handler) {
		RETURN_NULL();
	}

	RETURN_OBJ_COPY(handler);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_embed_proc_open_pipe_count, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_embed_proc_open_pipe_count)
{
	RETURN_LONG((zend_long) raidkon_unified_embed_proc_count_open_registry());
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_stream_native, 0, 2, IS_MIXED, 1)
	ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, args, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_stream_native)
{
	zend_string *internal;
	zval *args_array;
	zval stack_args[32];
	uint32_t num_args = 0;
	zend_ulong idx;
	zend_string *key;
	zval *item;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(internal)
		Z_PARAM_ARRAY(args_array)
	ZEND_PARSE_PARAMETERS_END();

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(args_array), idx, key, item) {
		if (num_args >= 32) {
			for (uint32_t i = 0; i < num_args; i++) {
				zval_ptr_dtor(&stack_args[i]);
			}
			RETURN_FALSE;
		}
		ZVAL_COPY(&stack_args[num_args], item);
		num_args++;
	} ZEND_HASH_FOREACH_END();

	if (raidkon_unified_stream_native_call(ZSTR_VAL(internal), stack_args, num_args, return_value) == FAILURE) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&stack_args[i]);
		}
		RETURN_FALSE;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}
}

static const zend_function_entry raidkon_unified_stream_functions[] = {
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		createResource,
		zif_raidkon_unified_polyfill_stream_create_resource,
		arginfo_raidkon_unified_polyfill_stream_create_resource
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		getHandlerFromResource,
		zif_raidkon_unified_polyfill_stream_get_handler_from_resource,
		arginfo_raidkon_unified_polyfill_stream_get_handler_from_resource
	)
	ZEND_FE(raidkon_unified_stream_native, arginfo_raidkon_unified_stream_native)
	ZEND_FE(raidkon_unified_embed_proc_open_pipe_count, arginfo_raidkon_unified_embed_proc_open_pipe_count)
	ZEND_FE_END
};

void raidkon_unified_stream_register_functions(int module_number)
{
	(void) module_number;
	zend_register_functions(NULL, raidkon_unified_stream_functions, NULL, MODULE_PERSISTENT);
}
