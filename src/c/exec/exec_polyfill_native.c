#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "exec_helpers.h"
#include "exec_internal.h"

zend_class_entry *raidkon_unified_exec_native_class_ce;

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_call, 0, 2, IS_MIXED, 0)
	ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, args, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Native, call)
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

static const zend_function_entry raidkon_exec_native_methods[] = {
	PHP_ME(Native, call, arginfo_raidkon_exec_native_call, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_exec_polyfill_native_minit(void)
{
	raidkon_unified_exec_native_class_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\polyfill\\exec\\Native",
		raidkon_exec_native_methods
	);
}

void raidkon_unified_exec_polyfill_native_mshutdown(void)
{
}
