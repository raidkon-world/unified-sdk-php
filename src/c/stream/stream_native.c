/*
 * Прямой вызов оригинальных internal stream-функций PHP из C/Native.inc.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "main/php_globals.h"
#include "Zend/zend_exceptions.h"
#include "stream_internal.h"
#include "stream_manifest.h"

#include <string.h>

#define RAIDKON_STREAM_OVERRIDE_ORIG_DEF(name) zif_handler raidkon_unified_orig_##name = NULL;
RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_ORIG_DEF)
#undef RAIDKON_STREAM_OVERRIDE_ORIG_DEF

zif_handler raidkon_unified_stream_get_orig_handler(const char *internal)
{
	if (!internal) {
		return NULL;
	}

#define RAIDKON_STREAM_OVERRIDE_ORIG_CASE(name) \
	if (strcmp(internal, #name) == 0) { \
		return raidkon_unified_orig_##name; \
	}

	RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_ORIG_CASE)
#undef RAIDKON_STREAM_OVERRIDE_ORIG_CASE

	return NULL;
}

static bool raidkon_unified_stream_select_interrupted(void)
{
	if (!PG(last_error_message)) {
		return 0;
	}

	return strstr(ZSTR_VAL(PG(last_error_message)), "Interrupted system call") != NULL;
}

static void raidkon_unified_reset_last_error(void)
{
	if (PG(last_error_message)) {
		zend_string_release(PG(last_error_message));
		PG(last_error_message) = NULL;
	}

	PG(last_error_type) = 0;
}

static bool raidkon_unified_stream_select_empty_arrays_value_error(void)
{
	zval *message;

	if (!EG(exception) || !zend_ce_value_error
		|| !instanceof_function(EG(exception)->ce, zend_ce_value_error)) {
		return 0;
	}

	message = zend_read_property(
		zend_ce_value_error,
		EG(exception),
		"message",
		sizeof("message") - 1,
		1,
		NULL
	);
	if (!message || Z_TYPE_P(message) != IS_STRING) {
		return 0;
	}

	return strstr(Z_STRVAL_P(message), "No stream arrays were passed") != NULL;
}

static zend_result raidkon_unified_stream_native_call_select(
	zend_function *func,
	zif_handler orig,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zend_result result = FAILURE;
	int old_reporting = EG(error_reporting);

	for (;;) {
		zend_bool bailout = 0;

		zend_try {
			EG(error_reporting) = 0;
			zend_call_known_function(func, NULL, NULL, return_value, num_args, args, NULL);
			EG(error_reporting) = old_reporting;
			result = EG(exception) ? FAILURE : SUCCESS;
		} zend_catch {
			EG(error_reporting) = old_reporting;
			if (raidkon_unified_stream_select_empty_arrays_value_error()) {
				zend_clear_exception();
				ZVAL_FALSE(return_value);
				result = SUCCESS;
				break;
			}
			bailout = 1;
		} zend_end_try();

		if (bailout) {
			zend_bailout();
		}

		if (raidkon_unified_stream_select_empty_arrays_value_error()) {
			zend_clear_exception();
			ZVAL_FALSE(return_value);
			result = SUCCESS;
			break;
		}

		if (result != SUCCESS) {
			break;
		}

		if (Z_TYPE_P(return_value) != IS_FALSE) {
			break;
		}

		if (!raidkon_unified_stream_select_interrupted()) {
			break;
		}

		raidkon_unified_reset_last_error();
	}

	return result;
}

zend_result raidkon_unified_stream_native_call(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zend_function *func;
	zif_handler orig;
	zif_handler current;
	zend_result result;

	if (!internal || !return_value) {
		return FAILURE;
	}

	orig = raidkon_unified_stream_get_orig_handler(internal);
	if (!orig) {
		return FAILURE;
	}

	func = zend_hash_str_find_ptr(EG(function_table), internal, strlen(internal));
	if (!func || func->type != ZEND_INTERNAL_FUNCTION) {
		return FAILURE;
	}

	current = func->internal_function.handler;
	func->internal_function.handler = orig;

	if (strcmp(internal, "stream_select") == 0) {
		result = raidkon_unified_stream_native_call_select(func, orig, args, num_args, return_value);
	} else {
		zval func_zv;

		ZVAL_STRING(&func_zv, internal);
		{
			zend_bool bailout = 0;

			zend_try {
				result = call_user_function(EG(function_table), NULL, &func_zv, return_value, num_args, args);
			} zend_catch {
				bailout = 1;
			} zend_end_try();

			zval_ptr_dtor(&func_zv);

			if (bailout) {
				func->internal_function.handler = current;
				zend_bailout();
			}
		}
	}

	func->internal_function.handler = current;

	return result;
}
