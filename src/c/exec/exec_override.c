/*
 * Перехват internal PHP exec-функций и переадресация в polyfill\exec\{func}.
 *
 * На MINIT handler каждой функции из exec_manifest.h заменяется на обёртку,
 * которая упаковывает аргументы в массив и вызывает polyfill\exec\{func}().
 * Если polyfill вернул FAILURE (класс не загружен, исключение), выполняется
 * fallback на сохранённый оригинальный handler.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "exec_internal.h"
#include "exec_manifest.h"

#include <string.h>

#define RAIDKON_OVERRIDE_ORIG_EXTERN(name) extern zif_handler raidkon_unified_orig_##name;
RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_ORIG_EXTERN)
#undef RAIDKON_OVERRIDE_ORIG_EXTERN

/*
 * Подменяет zif_handler internal-функции в CG(function_table).
 * Оригинал сохраняется в *orig_storage для последующего restore и native_call.
 */
static void raidkon_unified_exec_override_internal_handler(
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

	*orig_storage = func->internal_function.handler;
	func->internal_function.handler = replacement;
}

/* Восстанавливает handler, сохранённый при override_internal_handler. */
static void raidkon_unified_exec_restore_internal_handler(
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

/*
 * Общий обработчик для всех перехваченных функций: собирает ZEND_CALL_ARG
 * в индексированный массив и делегирует в invoke_meta_forward_args.
 */
static void raidkon_unified_exec_manifest_dispatch(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal,
	zif_handler orig_handler
)
{
	uint32_t num_args = ZEND_NUM_ARGS();
	zval php_args;

	array_init(&php_args);
	for (uint32_t i = 1; i <= num_args; i++) {
		zval *arg = ZEND_CALL_ARG(execute_data, i);
		Z_TRY_ADDREF_P(arg);
		add_next_index_zval(&php_args, arg);
	}

	if (raidkon_unified_exec_invoke_meta_forward_args(internal, &php_args, return_value) == FAILURE) {
		if (orig_handler) {
			orig_handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
		} else {
			RETURN_FALSE;
		}
	}

	zval_ptr_dtor(&php_args);
}

#define RAIDKON_OVERRIDE_BODY(name) \
static void raidkon_unified_##name##_override(INTERNAL_FUNCTION_PARAMETERS) \
{ \
	raidkon_unified_exec_manifest_dispatch(INTERNAL_FUNCTION_PARAM_PASSTHRU, #name, raidkon_unified_orig_##name); \
}

RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_BODY)
#undef RAIDKON_OVERRIDE_BODY

#define RAIDKON_OVERRIDE_SETUP(name) \
	raidkon_unified_exec_override_internal_handler( \
		#name, sizeof(#name) - 1, \
		raidkon_unified_##name##_override, \
		&raidkon_unified_orig_##name \
	);

#define RAIDKON_OVERRIDE_TEARDOWN(name) \
	raidkon_unified_exec_restore_internal_handler(#name, sizeof(#name) - 1, raidkon_unified_orig_##name); \
	raidkon_unified_orig_##name = NULL;

void raidkon_unified_exec_override_minit(void)
{
	RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_SETUP)
}

void raidkon_unified_exec_override_mshutdown(void)
{
	RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(RAIDKON_OVERRIDE_TEARDOWN)
}
