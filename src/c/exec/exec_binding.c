/*
 * PHP-биндинг raidkon_unified_exec_native(): мост из user-space Execute
 * в C-runtime без повторного прохождения через polyfill override.
 *
 * Используется Native.inc, когда нужно вызвать «настоящую» внутреннюю функцию PHP
 * (exec, proc_open, …) с уже собранным массивом аргументов.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "exec_internal.h"
#include "exec_helpers.h"
#include "../fs/ufsr/ufsr_internal.h"
#include "ext/standard/php_filestat.h"

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_exec_native, 0, 2, IS_MIXED, 1)
	ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, args, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_exec_native)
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

	/* Копируем позиционные аргументы из PHP-массива в zval-стек для call_user_function. */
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

	if (raidkon_unified_exec_native_call(ZSTR_VAL(internal), stack_args, num_args, return_value) == FAILURE) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&stack_args[i]);
		}
		RETURN_FALSE;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_exec_recover_embed_host_fs_state, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_exec_recover_embed_host_fs_state)
{
	ZEND_PARSE_PARAMETERS_NONE();

	raidkon_exec_request_ufsr_recover_after_embed_proc_epoch();
	if (!raidkon_exec_php_bridge_eval_is_active()) {
		php_clear_stat_cache(1, NULL, 0);
	}
}

static const zend_function_entry raidkon_unified_exec_functions[] = {
	ZEND_FE(raidkon_unified_exec_native, arginfo_raidkon_unified_exec_native)
	ZEND_FE(raidkon_unified_exec_recover_embed_host_fs_state, arginfo_raidkon_unified_exec_recover_embed_host_fs_state)
	ZEND_FE_END
};

void raidkon_unified_exec_register_functions(int module_number)
{
	zend_register_functions(NULL, raidkon_unified_exec_functions, NULL, module_number);
}
