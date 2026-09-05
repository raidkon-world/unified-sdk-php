#ifndef RAIDKON_UNIFIED_EXEC_INTERNAL_H
#define RAIDKON_UNIFIED_EXEC_INTERNAL_H

#include "php.h"

/* Установка override handler'ов для internal exec-функций PHP (MINIT). */
void raidkon_unified_exec_override_minit(void);

/* Восстановление оригинальных handler'ов (MShutdown). */
void raidkon_unified_exec_override_mshutdown(void);

/*
 * Маршрутизирует вызов в polyfill\exec\{func} из func.inc.
 * args_array — позиционный массив zval аргументов
 * перехваченной функции.
 */
zend_result raidkon_unified_exec_invoke_meta_forward_args(
	const char *internal,
	zval *args_array,
	zval *return_value
);

/*
 * proc_close polyfill via stack copy; sync ZVAL_NULL back to caller $proc when
 * the working copy was nulled (resource destroy ran inside polyfill).
 */
zend_result raidkon_unified_exec_forward_proc_close(zval *process, zval *return_value);

/* Возвращает сохранённый оригинальный zif_handler для имени internal-функции. */
zif_handler raidkon_unified_exec_get_orig_handler(const char *internal);

/*
 * Вызывает internal-функцию PHP напрямую через оригинальный handler,
 * временно подменяя entry в function_table (обход нашего override).
 */
zend_result raidkon_unified_exec_native_call(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

/* Регистрирует PHP_FUNCTION(raidkon_unified_exec_native). */
void raidkon_unified_exec_register_functions(int module_number);

#endif
