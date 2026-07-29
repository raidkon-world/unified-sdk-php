/*
 * Прямой вызов оригинальных internal exec-функций PHP из C/Native.inc.
 *
 * При MINIT override'ы сохраняют оригинальные zif_handler в raidkon_unified_orig_*.
 * native_call временно восстанавливает handler в function_table, вызывает функцию
 * через call_user_function и возвращает наш override на место — даже при исключении.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "exec_internal.h"
#include "exec_manifest.h"

#include <string.h>

#define RAIDKON_OVERRIDE_ORIG_DEF(name) zif_handler raidkon_unified_orig_##name = NULL;
RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_ORIG_DEF)
#undef RAIDKON_OVERRIDE_ORIG_DEF

zif_handler raidkon_unified_exec_get_orig_handler(const char *internal)
{
	if (!internal) {
		return NULL;
	}

#define RAIDKON_OVERRIDE_ORIG_CASE(name) \
	if (strcmp(internal, #name) == 0) { \
		return raidkon_unified_orig_##name; \
	}

	RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_ORIG_CASE)
#undef RAIDKON_OVERRIDE_ORIG_CASE

	return NULL;
}

zend_result raidkon_unified_exec_native_call(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zend_function *func;
	zif_handler orig;
	zif_handler current;
	zval func_zv;
	zend_result result;

	if (!internal || !return_value) {
		return FAILURE;
	}

	orig = raidkon_unified_exec_get_orig_handler(internal);
	if (!orig) {
		return FAILURE;
	}

	func = zend_hash_str_find_ptr(EG(function_table), internal, strlen(internal));
	if (!func || func->type != ZEND_INTERNAL_FUNCTION) {
		return FAILURE;
	}

	current = func->internal_function.handler;
	func->internal_function.handler = orig;

	ZVAL_STRING(&func_zv, internal);
	{
		zend_bool bailout = 0;

		zend_try {
			result = call_user_function(EG(function_table), NULL, &func_zv, return_value, num_args, args);
		} zend_catch {
			bailout = 1;
		} zend_end_try();

		/* Handler обязательно возвращаем до bail out, иначе override потеряется. */
		func->internal_function.handler = current;
		zval_ptr_dtor(&func_zv);

		if (bailout) {
			zend_bailout();
		}
	}

	return result;
}
