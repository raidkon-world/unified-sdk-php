#ifndef RAIDKON_UNIFIED_HOOKS_H
#define RAIDKON_UNIFIED_HOOKS_H

/*
 * Публичный C API для sibling-расширений (codeguard-binary).
 * Vendored copy: raidkon-codeguard-binary/sdk/php/src/c/unified_bridge/
 */

#include "php.h"

void raidkon_unified_bootstrap_spl_classes(void);
bool raidkon_unified_file_spl_is_bootstrapping(void);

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

void raidkon_unified_fs_alias_present_zval(zval *value);
bool raidkon_unified_fs_func_returns_path(const char *internal);
bool raidkon_unified_fs_is_auxiliary(const char *internal);

bool raidkon_fs_handler_resolve_present(zend_string *present_path, zval *handler_out);
bool raidkon_fs_handler_is_native_zval(const zval *handler);
bool raidkon_fs_handler_path_has_registered(const char *path, size_t path_len);
bool raidkon_fs_invoke_present(const char *internal, zend_string *canonical, zval *return_value);

zend_result raidkon_unified_fs_alias_resolve_zstr(zend_string *path, zval *resolved);
zend_result raidkon_unified_fs_alias_resolve_zstr_if_loaded(zend_string *path, zval *resolved);
zend_result raidkon_unified_fs_resolve_mount_path_zstr(zend_string *path, zval *resolved);
bool raidkon_unified_fs_func_has_second_path_arg(const char *internal);
void raidkon_unified_fs_resolve_path_args(
	zend_execute_data *execute_data,
	uint32_t skip,
	uint32_t num_args,
	const char *internal
);

#endif
