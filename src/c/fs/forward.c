/*
 * Forward helpers для raidkon\unified\fs\*.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "internal.h"

bool raidkon_unified_fs_entry(INTERNAL_FUNCTION_PARAMETERS, const char *internal, uint32_t *skip_out)
{
	(void)return_value;
	(void)execute_data;
	(void)internal;
	*skip_out = 0;

	return 0;
}

void raidkon_unified_file_forward_zend_skip(INTERNAL_FUNCTION_PARAMETERS, const char *internal, uint32_t skip)
{
	uint32_t num_args = ZEND_NUM_ARGS();
	uint32_t fwd_args;
	zval stack_args[32];
	zval *args = stack_args;
	zval func_zv;
	zend_result result;

	if (num_args < skip) {
		RETURN_FALSE;
	}

	fwd_args = num_args - skip;
	if (fwd_args > 32) {
		RETURN_FALSE;
	}

	if (fwd_args > 0) {
		for (uint32_t i = 0; i < fwd_args; i++) {
			zval *src = ZEND_CALL_ARG(execute_data, skip + i + 1);
			ZVAL_COPY(&args[i], src);
		}
	}

	ZVAL_STRING(&func_zv, internal);
	result = call_user_function(EG(function_table), NULL, &func_zv, return_value, fwd_args, args);
	zval_ptr_dtor(&func_zv);

	if (fwd_args > 0) {
		for (uint32_t i = 0; i < fwd_args; i++) {
			if (Z_TYPE(args[i]) == IS_RESOURCE && Z_RES(args[i]) != NULL) {
				GC_ADDREF(Z_RES(args[i]));
			}
			zval_ptr_dtor(&args[i]);
		}
	}

	if (result == FAILURE) {
		RETURN_FALSE;
	}
}
