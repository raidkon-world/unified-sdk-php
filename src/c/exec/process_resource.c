/*
 * Virtual proc resource: ExecuteProcessInterface handler behind a PHP resource
 * (lifecycle mirrors stream createResource + stream_ops_close).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_interfaces.h"
#include "process_resource.h"
#include "exec_helpers.h"
#include "../bootstrap.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define RAIDKON_BASE_PROCESS_INTERFACE "raidkon\\unified\\polyfill\\exec\\interfaces\\BaseProcessInterface"

typedef struct {
	zend_object *handler;
	zend_bool closed;
	zend_bool orphan_retained;
	zend_bool release_decided;
	zend_bool release_handler;
} raidkon_unified_process_resource_data;

static int le_raidkon_unified_process;

static HashTable raidkon_deferred_process_handlers;
static HashTable raidkon_deferred_process_resource_destroys;
static uint32_t raidkon_process_release_depth;

static bool raidkon_process_diag_enabled(void)
{
	const char *enabled = getenv("RCG_EMBED_PROC_DIAG");

	return enabled != NULL && strcmp(enabled, "1") == 0;
}

static void raidkon_process_diag(const char *format, ...)
{
	va_list args;

	if (!raidkon_process_diag_enabled()) {
		return;
	}

	va_start(args, format);
	(void) vdprintf(9, format, args);
	va_end(args);
}

static zend_class_entry *raidkon_unified_process_lookup_interface_ce(const char *name)
{
	zend_string *ce_name;
	zend_class_entry *ce;

	raidkon_unified_bootstrap_spl_classes();

	ce_name = zend_string_init(name, strlen(name), 0);
	ce = zend_lookup_class(ce_name);
	zend_string_release(ce_name);

	return ce;
}

static bool raidkon_unified_process_instanceof(zend_object *object, const char *interface_name)
{
	zend_class_entry *interface_ce;

	interface_ce = raidkon_unified_process_lookup_interface_ce(interface_name);
	if (!interface_ce) {
		return 0;
	}

	return instanceof_function(object->ce, interface_ce);
}

static bool raidkon_unified_process_invoke(
	zend_object *handler,
	const char *method,
	zval *retval,
	uint32_t argc,
	zval *arg1,
	zval *arg2
)
{
	if (!handler) {
		ZVAL_UNDEF(retval);
		return 0;
	}

	raidkon_unified_bootstrap_spl_classes();

	ZVAL_UNDEF(retval);
	zend_call_method(
		handler,
		handler->ce,
		NULL,
		method,
		strlen(method),
		retval,
		argc,
		argc > 0 ? arg1 : NULL,
		argc > 1 ? arg2 : NULL
	);

	return Z_TYPE_P(retval) != IS_UNDEF;
}

static bool raidkon_unified_process_handler_bool(zend_object *handler, const char *method)
{
	zval retval;
	bool result = 0;

	if (!raidkon_unified_process_invoke(handler, method, &retval, 0, NULL, NULL)) {
		return 0;
	}

	result = Z_TYPE(retval) == IS_TRUE;
	zval_ptr_dtor(&retval);

	return result;
}

static bool raidkon_unified_process_should_close_handler(zend_object *handler)
{
	if (!handler) {
		return 0;
	}

	if (raidkon_unified_process_instanceof(handler, RAIDKON_BASE_PROCESS_INTERFACE)) {
		return raidkon_unified_process_handler_bool(handler, "shouldCloseHandlerWhenResourceCloses");
	}

	return 1;
}

static void raidkon_unified_process_handler_close(zend_object *handler)
{
	zval retval;

	if (!handler) {
		return;
	}

	if (!raidkon_unified_process_invoke(handler, "close", &retval, 0, NULL, NULL)) {
		return;
	}

	zval_ptr_dtor(&retval);
}

static bool raidkon_unified_process_should_release_handler(zend_object *handler)
{
	bool release;

	if (!handler) {
		return 0;
	}

	if (raidkon_unified_process_instanceof(handler, RAIDKON_BASE_PROCESS_INTERFACE)) {
		raidkon_process_diag(
			"[unified-release] enter depth=%u handler=%u\n",
			(unsigned int) raidkon_process_release_depth,
			(unsigned int) handler->handle
		);
		raidkon_process_release_depth++;
		release = raidkon_unified_process_handler_bool(
			handler,
			"shouldReleaseHandlerWhenResourceDestroyed"
		);
		raidkon_process_release_depth--;
		raidkon_process_diag(
			"[unified-release] exit depth=%u handler=%u result=%d\n",
			(unsigned int) raidkon_process_release_depth,
			(unsigned int) handler->handle,
			release ? 1 : 0
		);
		return release;
	}

	return 1;
}

static void raidkon_unified_process_resource_wrapper_free(raidkon_unified_process_resource_data *data)
{
	if (!data) {
		return;
	}

	if (
		data->handler
		&& (
			!data->closed
			|| (
				data->release_decided
					? data->release_handler
					: raidkon_unified_process_should_release_handler(data->handler)
			)
		)
	) {
		OBJ_RELEASE(data->handler);
		data->handler = NULL;
	}

	efree(data);
}

static void raidkon_unified_process_resource_dtor(zend_resource *res)
{
	raidkon_unified_process_resource_data *data = (raidkon_unified_process_resource_data *) res->ptr;

	if (!data) {
		return;
	}

	raidkon_process_diag(
		"[unified-resource] dtor res=%u handler=%u closed=%d orphan=%d\n",
		(unsigned int) res->handle,
		data->handler ? (unsigned int) data->handler->handle : 0,
		data->closed ? 1 : 0,
		data->orphan_retained ? 1 : 0
	);
	if (!data->closed && data->handler) {
		if (raidkon_unified_process_should_close_handler(data->handler)) {
			raidkon_unified_process_handler_close(data->handler);
		}
	}

	raidkon_unified_process_resource_wrapper_free(data);
	res->ptr = NULL;
}

bool raidkon_unified_process_validate_handler(zend_object *handler, char *error, size_t error_size)
{
	if (!handler || error_size == 0) {
		return 0;
	}

	error[0] = '\0';

	if (!raidkon_unified_process_instanceof(handler, RAIDKON_EXECUTE_PROCESS_INTERFACE)) {
		snprintf(error, error_size,
			"process must implement %s",
			RAIDKON_EXECUTE_PROCESS_INTERFACE);
		return 0;
	}

	return 1;
}

static raidkon_unified_process_resource_data *raidkon_unified_process_resource_data_from(zval *value)
{
	zend_resource *res;

	if (!value || Z_TYPE_P(value) != IS_RESOURCE) {
		return NULL;
	}

	res = Z_RES_P(value);
	if (res->type != le_raidkon_unified_process) {
		return NULL;
	}

	return (raidkon_unified_process_resource_data *) res->ptr;
}

bool raidkon_unified_process_resource_is(zval *value)
{
	return raidkon_unified_process_resource_data_from(value) != NULL;
}

zend_object *raidkon_unified_process_resource_get_handler(zval *value)
{
	raidkon_unified_process_resource_data *data = raidkon_unified_process_resource_data_from(value);

	if (!data || !data->handler) {
		return NULL;
	}

	return data->handler;
}

zend_resource *raidkon_unified_process_resource_create(zend_object *handler)
{
	raidkon_unified_process_resource_data *data;
	zend_resource *res;

	if (!handler) {
		return NULL;
	}

	data = ecalloc(1, sizeof(*data));
	data->handler = handler;
	data->closed = 0;
	data->release_decided = 0;
	data->release_handler = 0;
	GC_ADDREF(handler);

	res = zend_register_resource(data, le_raidkon_unified_process);
	if (!res) {
		raidkon_unified_process_resource_wrapper_free(data);
		return NULL;
	}

	return res;
}

void raidkon_unified_process_resource_mark_closed(zval *value)
{
	raidkon_unified_process_resource_data *data = raidkon_unified_process_resource_data_from(value);

	if (!data || data->closed) {
		return;
	}

	data->closed = 1;
}

void raidkon_unified_process_resource_mark_release_decision(zval *value, bool release)
{
	raidkon_unified_process_resource_data *data = raidkon_unified_process_resource_data_from(value);

	if (!data) {
		return;
	}

	data->release_decided = 1;
	data->release_handler = release ? 1 : 0;
}

void raidkon_unified_process_resource_mark_orphan_retained(zval *value)
{
	raidkon_unified_process_resource_data *data = raidkon_unified_process_resource_data_from(value);

	if (!data) {
		return;
	}

	data->orphan_retained = 1;
}

void raidkon_unified_process_resource_clear_handler(zval *value)
{
	raidkon_unified_process_resource_data *data = raidkon_unified_process_resource_data_from(value);

	if (!data) {
		return;
	}

	data->handler = NULL;
}

void raidkon_unified_process_resource_defer_handler_release(zend_object *handler)
{
	if (!handler) {
		return;
	}

	zend_hash_index_update_ptr(
		&raidkon_deferred_process_handlers,
		(zend_ulong) handler->handle,
		handler
	);
}

void raidkon_unified_process_resource_flush_deferred_handler_releases(void)
{
	zend_ulong key;
	zend_object *handler;

	if (zend_hash_num_elements(&raidkon_deferred_process_handlers) == 0) {
		return;
	}
	raidkon_exec_diag("deferred-handler-release-begin");

	zend_gc_collect_cycles();

	ZEND_HASH_FOREACH_NUM_KEY_PTR(&raidkon_deferred_process_handlers, key, handler) {
		if (handler) {
			zval retval;

			ZVAL_UNDEF(&retval);
			zend_call_method(
				handler,
				handler->ce,
				NULL,
				"releaseHandlerResources",
				sizeof("releaseHandlerResources") - 1,
				&retval,
				0,
				NULL,
				NULL
			);
			if (Z_TYPE(retval) != IS_UNDEF) {
				zval_ptr_dtor(&retval);
			}
			OBJ_RELEASE(handler);
		}
	} ZEND_HASH_FOREACH_END();

	zend_hash_clean(&raidkon_deferred_process_handlers);
	raidkon_exec_diag("deferred-handler-release-end");
}

void raidkon_unified_process_resource_destroy(zval *value)
{
	zend_resource *res;
	raidkon_unified_process_resource_data *data;

	if (!raidkon_unified_process_resource_is(value)) {
		return;
	}

	res = Z_RES_P(value);
	data = raidkon_unified_process_resource_data_from(value);
	if (
		raidkon_exec_php_bridge_eval_is_active()
		|| (data && data->orphan_retained)
	) {
		GC_ADDREF(res);
		zend_hash_next_index_insert_ptr(&raidkon_deferred_process_resource_destroys, res);
		ZVAL_NULL(value);
		return;
	}

	zend_list_close(res);
	ZVAL_NULL(value);
}

void raidkon_unified_process_resource_flush_deferred_destroys(void)
{
	zend_ulong key;
	zend_resource *res;

	if (raidkon_exec_php_bridge_eval_is_active()) {
		return;
	}

	if (zend_hash_num_elements(&raidkon_deferred_process_resource_destroys) == 0) {
		return;
	}
	raidkon_exec_diag("deferred-resource-destroy-begin");

	ZEND_HASH_FOREACH_NUM_KEY_PTR(&raidkon_deferred_process_resource_destroys, key, res) {
		if (res) {
			zend_list_close(res);
		}
	} ZEND_HASH_FOREACH_END();

	zend_hash_clean(&raidkon_deferred_process_resource_destroys);
	raidkon_exec_diag("deferred-resource-destroy-end");
}

void raidkon_unified_process_resource_release_handler(zend_object *handler)
{
	if (!handler) {
		return;
	}

	OBJ_RELEASE(handler);
}

void raidkon_unified_process_resource_release_handler_now(zend_object *handler)
{
	zval retval;

	if (!handler) {
		return;
	}

	ZVAL_UNDEF(&retval);
	zend_call_method(
		handler,
		handler->ce,
		NULL,
		"releaseHandlerResources",
		sizeof("releaseHandlerResources") - 1,
		&retval,
		0,
		NULL,
		NULL
	);
	if (Z_TYPE(retval) != IS_UNDEF) {
		zval_ptr_dtor(&retval);
	}
	OBJ_RELEASE(handler);
}

void raidkon_unified_process_resource_minit(void)
{
	le_raidkon_unified_process = zend_register_list_destructors_ex(
		raidkon_unified_process_resource_dtor,
		NULL,
		"raidkon unified process",
		MODULE_PERSISTENT
	);
	zend_hash_init(&raidkon_deferred_process_handlers, 4, NULL, NULL, 0);
	zend_hash_init(&raidkon_deferred_process_resource_destroys, 4, NULL, NULL, 0);
}

void raidkon_unified_process_resource_mshutdown(void)
{
	raidkon_unified_process_resource_flush_deferred_destroys();
	zend_hash_destroy(&raidkon_deferred_process_resource_destroys);
	zend_hash_destroy(&raidkon_deferred_process_handlers);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_exec_create_resource, 0, 1, IS_RESOURCE, 0)
	ZEND_ARG_TYPE_INFO(0, process, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_create_resource)
{
	zend_object *handler;
	zend_resource *res;
	char error[512];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ(handler)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_unified_process_validate_handler(handler, error, sizeof(error))) {
		zend_throw_error(NULL,
			"raidkon\\unified\\polyfill\\exec\\createResource(): %s",
			error);
		RETURN_THROWS();
	}

	res = raidkon_unified_process_resource_create(handler);
	if (!res) {
		zend_throw_error(NULL,
			"raidkon\\unified\\polyfill\\exec\\createResource(): failed to allocate process resource");
		RETURN_THROWS();
	}

	RETURN_RES(res);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_exec_process_from_resource, 0, 1, IS_OBJECT, 1)
	ZEND_ARG_TYPE_INFO(0, resource, IS_RESOURCE, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_process_from_resource)
{
	zval *resource;
	zend_object *handler;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_RESOURCE(resource)
	ZEND_PARSE_PARAMETERS_END();

	handler = raidkon_unified_process_resource_get_handler(resource);
	if (!handler) {
		RETURN_NULL();
	}

	RETURN_OBJ_COPY(handler);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_exec_is_process_resource, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, resource, IS_RESOURCE, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_is_process_resource)
{
	zval *resource;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_RESOURCE(resource)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_unified_process_resource_is(resource));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_exec_mark_process_resource_closed, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, resource, IS_RESOURCE, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_mark_process_resource_closed)
{
	zval *resource;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_RESOURCE(resource)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_process_resource_mark_closed(resource);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_exec_destroy_process_resource, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, resource, IS_RESOURCE, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_destroy_process_resource)
{
	zval *resource;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_RESOURCE(resource)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_process_resource_destroy(resource);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_polyfill_exec_release_process_handler, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, process, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_release_process_handler)
{
	zend_object *handler;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ(handler)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_process_resource_release_handler(handler);
}

static const zend_function_entry raidkon_unified_process_resource_functions[] = {
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\exec",
		createResource,
		zif_raidkon_unified_polyfill_exec_create_resource,
		arginfo_raidkon_unified_polyfill_exec_create_resource
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\exec",
		processFromResource,
		zif_raidkon_unified_polyfill_exec_process_from_resource,
		arginfo_raidkon_unified_polyfill_exec_process_from_resource
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\exec",
		isProcessResource,
		zif_raidkon_unified_polyfill_exec_is_process_resource,
		arginfo_raidkon_unified_polyfill_exec_is_process_resource
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\exec",
		markProcessResourceClosed,
		zif_raidkon_unified_polyfill_exec_mark_process_resource_closed,
		arginfo_raidkon_unified_polyfill_exec_mark_process_resource_closed
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\exec",
		destroyProcessResource,
		zif_raidkon_unified_polyfill_exec_destroy_process_resource,
		arginfo_raidkon_unified_polyfill_exec_destroy_process_resource
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\exec",
		releaseProcessHandler,
		zif_raidkon_unified_polyfill_exec_release_process_handler,
		arginfo_raidkon_unified_polyfill_exec_release_process_handler
	)
	ZEND_FE_END
};

void raidkon_unified_process_resource_register_functions(int module_number)
{
	zend_register_functions(NULL, raidkon_unified_process_resource_functions, NULL, MODULE_PERSISTENT);
}
