/*
 * Перехват internal PHP stream_select и переадресация в polyfill C handler.
 * stream_select($read, $write, $except) требует by-ref — не копировать аргументы в массив.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "stream_internal.h"
#include "stream_manifest.h"

#include <string.h>

#define RAIDKON_STREAM_OVERRIDE_ORIG_EXTERN(name) extern zif_handler raidkon_unified_orig_##name;
RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_ORIG_EXTERN)
#undef RAIDKON_STREAM_OVERRIDE_ORIG_EXTERN

extern void zif_raidkon_unified_polyfill_stream_stream_select(INTERNAL_FUNCTION_PARAMETERS);

static void raidkon_unified_stream_override_internal_handler(
	const char *name,
	size_t name_len,
	zif_handler replacement,
	zif_handler *orig_storage
)
{
	zend_function *func = zend_hash_str_find_ptr(CG(function_table), name, name_len);

	if (!func || func->type != ZEND_INTERNAL_FUNCTION || !orig_storage) {
		return;
	}

	if (*orig_storage && func->internal_function.handler == replacement) {
		return;
	}

	*orig_storage = func->internal_function.handler;
	func->internal_function.handler = replacement;
}

static void raidkon_unified_stream_restore_internal_handler(
	const char *name,
	size_t name_len,
	zif_handler orig_handler
)
{
	zend_function *func;

	if (!orig_handler) {
		return;
	}

	func = zend_hash_str_find_ptr(CG(function_table), name, name_len);
	if (func && func->type == ZEND_INTERNAL_FUNCTION) {
		func->internal_function.handler = orig_handler;
	}
}

static void raidkon_unified_stream_select_override(INTERNAL_FUNCTION_PARAMETERS)
{
	zif_raidkon_unified_polyfill_stream_stream_select(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

extern void zif_raidkon_unified_polyfill_stream_fclose(INTERNAL_FUNCTION_PARAMETERS);

static void raidkon_unified_fclose_override(INTERNAL_FUNCTION_PARAMETERS)
{
	zif_raidkon_unified_polyfill_stream_fclose(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

#define RAIDKON_STREAM_OVERRIDE_SETUP(name) \
	raidkon_unified_stream_override_internal_handler( \
		#name, sizeof(#name) - 1, \
		raidkon_unified_##name##_override, \
		&raidkon_unified_orig_##name \
	);

#define RAIDKON_STREAM_OVERRIDE_TEARDOWN(name) \
	raidkon_unified_stream_restore_internal_handler(#name, sizeof(#name) - 1, raidkon_unified_orig_##name); \
	raidkon_unified_orig_##name = NULL;

void raidkon_unified_stream_override_minit(void)
{
	RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_SETUP)
}

void raidkon_unified_stream_override_rinit(void)
{
	RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_SETUP)
}

void raidkon_unified_stream_override_mshutdown(void)
{
	RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_TEARDOWN)
}
