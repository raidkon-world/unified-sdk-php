#ifndef FS_INTERNAL_H
#define FS_INTERNAL_H

#include "php.h"
#include "../raidkon_php_compat.h"

#define RAIDKON_UNIFIED_FS_FE(zend_name, c_handler, arginfo) \
	ZEND_RAW_FENTRY("raidkon\\unified\\polyfill\\fs\\" zend_name, c_handler, arginfo, ZEND_ACC_PUBLIC, NULL, NULL)

#include "orig_handlers.h"

zend_result raidkon_unified_file_call_internal(const char *name, zval *return_value, uint32_t num_args, zval *args);

bool raidkon_unified_fs_entry(INTERNAL_FUNCTION_PARAMETERS, const char *internal, uint32_t *skip_out);

void raidkon_unified_file_forward_zend_skip(INTERNAL_FUNCTION_PARAMETERS, const char *internal, uint32_t skip);

void raidkon_unified_file_forward_zend(INTERNAL_FUNCTION_PARAMETERS, const char *internal);

PHP_FUNCTION(raidkon_unified_file_realpath);

bool raidkon_unified_file_path_has_wrapper(const char *path, size_t path_len);

void raidkon_unified_file_io_register_functions(void);
void raidkon_unified_file_write_policy_mshutdown(void);
void raidkon_unified_file_register_functions(void);

bool raidkon_unified_fs_func_has_second_path_arg(const char *internal);
bool raidkon_unified_fs_bind_try_intercept(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal,
	uint32_t skip
);

zend_result raidkon_unified_fs_alias_resolve_zstr_if_loaded(zend_string *path, zval *resolved);

zend_result raidkon_unified_fs_alias_resolve_zstr(zend_string *path, zval *resolved);

void raidkon_unified_fs_alias_present_zval(zval *value);

zend_result raidkon_unified_fs_resolve_mount_path_zstr(zend_string *path, zval *resolved);

bool raidkon_unified_fs_func_returns_path(const char *internal);

void raidkon_unified_fs_resolve_path_args(
	zend_execute_data *execute_data,
	uint32_t skip,
	uint32_t num_args,
	const char *internal
);

void raidkon_unified_fs_resolve_path_slots(zval *base, uint32_t path_slots);

zend_result raidkon_unified_fs_invoke_zval(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

zend_result raidkon_unified_fs_invoke_from_execute(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal
);

bool raidkon_unified_fs_is_auxiliary(const char *internal);

zend_result raidkon_unified_fs_invoke_meta_forward_args(
	const char *internal,
	zval *args_array,
	zval *return_value
);

zend_result raidkon_unified_fs_invoke_meta_forward(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

	void raidkon_unified_file_forward_native_fallback(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal,
	uint32_t skip
);

#endif
