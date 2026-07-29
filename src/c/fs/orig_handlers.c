/*
 * Saved Zend handlers for native fallback (native Fs, tree, binding).
 * Populated by codeguard-binary override_minit when hooks are active.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "orig_handlers.h"

#include <string.h>

zif_handler raidkon_unified_orig_stream_resolve_include_path = NULL;
zif_handler raidkon_unified_orig_chdir = NULL;
zif_handler raidkon_unified_orig_getcwd = NULL;

#define RAIDKON_OVERRIDE_ORIG_DEF(name) zif_handler raidkon_unified_orig_##name = NULL;
RAIDKON_UNIFIED_FILE_OVERRIDE_FUNCS(RAIDKON_OVERRIDE_ORIG_DEF)
#undef RAIDKON_OVERRIDE_ORIG_DEF

static bool raidkon_unified_orig_call_direct(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zval func_zv;
	zend_result result;

	ZVAL_STRING(&func_zv, internal);
	for (uint32_t i = 0; i < num_args; i++) {
		if (Z_TYPE(args[i]) == IS_RESOURCE && Z_RES(args[i]) != NULL) {
			GC_ADDREF(Z_RES(args[i]));
		}
	}
	{
		zend_bool bailout = 0;

		zend_try {
			result = call_user_function(EG(function_table), NULL, &func_zv, return_value, num_args, args);
		} zend_catch {
			bailout = 1;
		} zend_end_try();

		zval_ptr_dtor(&func_zv);

		if (bailout) {
			zend_bailout();
		}
	}

	return result == SUCCESS;
}

zif_handler raidkon_unified_orig_lookup(const char *internal)
{
	if (!internal) {
		return NULL;
	}

#define RAIDKON_UNIFIED_ORIG_LOOKUP_CASE(name) \
	if (strcmp(internal, #name) == 0) { \
		return raidkon_unified_orig_##name; \
	}

	RAIDKON_UNIFIED_FILE_OVERRIDE_FUNCS(RAIDKON_UNIFIED_ORIG_LOOKUP_CASE)
#undef RAIDKON_UNIFIED_ORIG_LOOKUP_CASE

	if (strcmp(internal, "chdir") == 0) {
		return raidkon_unified_orig_chdir;
	}
	if (strcmp(internal, "getcwd") == 0) {
		return raidkon_unified_orig_getcwd;
	}

	return NULL;
}

bool raidkon_unified_orig_call(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zend_function *func;
	zif_handler orig;
	zif_handler saved;
	zval func_zv;
	zend_result result;

	if (!internal || !return_value) {
		return 0;
	}

	orig = raidkon_unified_orig_lookup(internal);
	if (!orig) {
		return raidkon_unified_orig_call_direct(internal, args, num_args, return_value);
	}

	func = zend_hash_str_find_ptr(EG(function_table), internal, strlen(internal));
	if (!func || func->type != ZEND_INTERNAL_FUNCTION) {
		return 0;
	}

	saved = func->internal_function.handler;
	func->internal_function.handler = orig;

	ZVAL_STRING(&func_zv, internal);
	for (uint32_t i = 0; i < num_args; i++) {
		if (Z_TYPE(args[i]) == IS_RESOURCE && Z_RES(args[i]) != NULL) {
			GC_ADDREF(Z_RES(args[i]));
		}
	}
	{
		zend_bool bailout = 0;

		zend_try {
			result = call_user_function(EG(function_table), NULL, &func_zv, return_value, num_args, args);
		} zend_catch {
			bailout = 1;
		} zend_end_try();

		func->internal_function.handler = saved;
		zval_ptr_dtor(&func_zv);

		if (bailout) {
			zend_bailout();
		}
	}

	return result == SUCCESS;
}
