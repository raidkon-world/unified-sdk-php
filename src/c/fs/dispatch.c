/*
 * Unified FS dispatch: C override → polyfill\fs\{func}() → InvokeMeta::forward().
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "internal.h"
#include "../bootstrap.h"
#include "api.h"

static zend_result raidkon_unified_fs_call_polyfill_func(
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

	if (snprintf(fqfn, sizeof(fqfn), "raidkon\\unified\\polyfill\\fs\\%s", internal) >= (int) sizeof(fqfn)) {
		return FAILURE;
	}

	if (!zend_hash_str_exists(EG(function_table), fqfn, strlen(fqfn))) {
		return FAILURE;
	}

	result = raidkon_unified_file_call_internal(fqfn, return_value, num_args, stack_args);

	if (EG(exception)) {
		return FAILURE;
	}

	return result == SUCCESS ? SUCCESS : FAILURE;
}

zend_result raidkon_unified_fs_invoke_meta_forward_args(
	const char *internal,
	zval *args_array,
	zval *return_value
)
{
	zval stack_args[32];
	uint32_t num_args;

	if (!args_array || Z_TYPE_P(args_array) != IS_ARRAY) {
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

	return raidkon_unified_fs_call_polyfill_func(internal, stack_args, num_args, return_value);
}

zend_result raidkon_unified_fs_invoke_meta_forward(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zval stack_args[32];

	if (!args) {
		return FAILURE;
	}

	if (num_args > 32) {
		return FAILURE;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		ZVAL_COPY(&stack_args[i], &args[i]);
	}

	return raidkon_unified_fs_call_polyfill_func(internal, stack_args, num_args, return_value);
}

static bool raidkon_fs_dispatch_func_intercepts(const char *internal)
{
	return strcmp(internal, "is_writable") == 0
		|| strcmp(internal, "is_readable") == 0
		|| strcmp(internal, "is_executable") == 0
		|| strcmp(internal, "file_exists") == 0
		|| strcmp(internal, "is_dir") == 0
		|| strcmp(internal, "is_file") == 0
		|| strcmp(internal, "is_link") == 0
		|| strcmp(internal, "readlink") == 0
		|| strcmp(internal, "lstat") == 0
		|| strcmp(internal, "stat") == 0
		|| strcmp(internal, "file_put_contents") == 0
		|| strcmp(internal, "unlink") == 0
		|| strcmp(internal, "mkdir") == 0
		|| strcmp(internal, "rmdir") == 0
		|| strcmp(internal, "symlink") == 0
		|| strcmp(internal, "chmod") == 0
		|| strcmp(internal, "file_get_contents") == 0
		|| strcmp(internal, "readfile") == 0
		|| strcmp(internal, "md5_file") == 0
		|| strcmp(internal, "scandir") == 0
		|| strcmp(internal, "opendir") == 0
		|| strcmp(internal, "realpath") == 0
		|| strcmp(internal, "pathinfo") == 0
		|| strcmp(internal, "chdir") == 0
		|| strcmp(internal, "copy") == 0
		|| strcmp(internal, "rename") == 0
		|| strcmp(internal, "link") == 0
		|| strcmp(internal, "touch") == 0
		|| strcmp(internal, "chown") == 0
		|| strcmp(internal, "chgrp") == 0;
}

static zend_result raidkon_fs_dispatch_call_php(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	return raidkon_unified_fs_invoke_meta_forward(internal, args, num_args, return_value);
}

bool raidkon_fs_dispatch_intercept(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zval dispatch_result;
	zend_result call_result;

	if (!raidkon_fs_dispatch_func_intercepts(internal)) {
		return 0;
	}

	call_result = raidkon_fs_dispatch_call_php(internal, args, num_args, &dispatch_result);
	if (call_result == FAILURE) {
		return 0;
	}

	if (Z_TYPE(dispatch_result) == IS_NULL) {
		zval_ptr_dtor(&dispatch_result);
		return 0;
	}

	ZVAL_COPY(return_value, &dispatch_result);
	zval_ptr_dtor(&dispatch_result);

	if (raidkon_unified_fs_func_returns_path(internal)) {
		raidkon_unified_fs_alias_present_zval(return_value);
	}

	return 1;
}

bool raidkon_unified_fs_bind_try_intercept(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal,
	uint32_t skip
)
{
	uint32_t num_args = ZEND_NUM_ARGS();
	uint32_t fwd_args;
	zval php_args[32];

	if (!raidkon_fs_dispatch_func_intercepts(internal)) {
		return 0;
	}

	if (num_args < skip) {
		return 0;
	}

	fwd_args = num_args - skip;
	if (fwd_args > 32) {
		return 0;
	}

	for (uint32_t i = 0; i < fwd_args; i++) {
		zval *src = ZEND_CALL_ARG(execute_data, skip + i + 1);
		ZVAL_COPY(&php_args[i], src);
	}

	if (raidkon_fs_dispatch_intercept(internal, php_args, fwd_args, return_value)) {
		for (uint32_t i = 0; i < fwd_args; i++) {
			zval_ptr_dtor(&php_args[i]);
		}
		return 1;
	}

	for (uint32_t i = 0; i < fwd_args; i++) {
		zval_ptr_dtor(&php_args[i]);
	}

	return 0;
}

php_stream *raidkon_fs_fopen(zend_string *present_path, const char *mode)
{
	zend_string *resolved;
	zend_string *stream_path;
	php_stream *stream;

	if (!present_path || !mode) {
		return NULL;
	}

	resolved = raidkon_fs_resolve_mount_path(present_path);
	stream_path = raidkon_fs_resolve(resolved);
	zend_string_release(resolved);

	stream = php_stream_open_wrapper(ZSTR_VAL(stream_path), mode, REPORT_ERRORS, NULL);
	zend_string_release(stream_path);

	return stream;
}
