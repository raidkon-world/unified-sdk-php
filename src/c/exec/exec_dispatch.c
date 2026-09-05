/*
 * Unified exec dispatch: C override → polyfill\exec\{func}() из func.inc.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "exec_internal.h"
#include "../bootstrap.h"

static zend_result raidkon_unified_exec_call_internal(
	const char *name,
	zval *return_value,
	uint32_t num_args,
	zval *args
)
{
	zval func;
	zend_result result;

	ZVAL_STRING(&func, name);
	result = call_user_function(EG(function_table), NULL, &func, return_value, num_args, args);
	zval_ptr_dtor(&func);
	if (num_args > 0 && args != NULL) {
		for (uint32_t i = 0; i < num_args; i++) {
			/* zend_get_parameters_array_ex uses ZVAL_COPY_VALUE — для resource
			 * refcount не увеличивается; без ADDREF zval_ptr_dtor закрывает поток. */
			if (Z_TYPE(args[i]) == IS_RESOURCE && Z_RES(args[i]) != NULL) {
				GC_ADDREF(Z_RES(args[i]));
			}
			zval_ptr_dtor(&args[i]);
		}
	}

	return result;
}

static zend_result raidkon_unified_exec_call_polyfill_func(
	const char *internal,
	zval *stack_args,
	uint32_t num_args,
	zval *return_value
)
{
	char fqfn[96];
	zend_result result;

	if (!internal || !return_value || num_args > 32) {
		return FAILURE;
	}

	if (raidkon_unified_file_spl_is_bootstrapping()) {
		return FAILURE;
	}

	raidkon_unified_bootstrap_spl_classes_unless_bootstrapping();

	if (snprintf(fqfn, sizeof(fqfn), "raidkon\\unified\\polyfill\\exec\\%s", internal) >= (int) sizeof(fqfn)) {
		return FAILURE;
	}

	if (!zend_hash_str_exists(EG(function_table), fqfn, strlen(fqfn))) {
		return FAILURE;
	}

	result = raidkon_unified_exec_call_internal(fqfn, return_value, num_args, stack_args);

	if (EG(exception)) {
		return FAILURE;
	}

	return result == SUCCESS ? SUCCESS : FAILURE;
}

zend_result raidkon_unified_exec_invoke_meta_forward_args(
	const char *internal,
	zval *args_array,
	zval *return_value
)
{
	zval stack_args[32];
	uint32_t num_args;

	if (!internal || !args_array || Z_TYPE_P(args_array) != IS_ARRAY || !return_value) {
		return FAILURE;
	}

	num_args = (uint32_t) zend_hash_num_elements(Z_ARRVAL_P(args_array));
	if (num_args > 32) {
		return FAILURE;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		zval *arg = zend_hash_index_find(Z_ARRVAL_P(args_array), i);

		if (!arg) {
			return FAILURE;
		}
		ZVAL_COPY(&stack_args[i], arg);
	}

	return raidkon_unified_exec_call_polyfill_func(internal, stack_args, num_args, return_value);
}

zend_result raidkon_unified_exec_forward_proc_close(zval *process, zval *return_value)
{
	zval stack_args[1];
	zend_result result;

	if (!process || !return_value) {
		return FAILURE;
	}

	ZVAL_COPY(&stack_args[0], process);
	result = raidkon_unified_exec_call_polyfill_func("proc_close", stack_args, 1, return_value);
	if (result != SUCCESS) {
		if (Z_TYPE(stack_args[0]) != IS_UNDEF) {
			zval_ptr_dtor(&stack_args[0]);
		}
		return result;
	}

	/* Polyfill destroy list_closes the resource; caller zval must not keep a closed handle. */
	if (Z_TYPE_P(process) != IS_NULL) {
		ZVAL_NULL(process);
	}

	return SUCCESS;
}
