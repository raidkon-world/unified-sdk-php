/*
 * Unified FS invoke: PHP invoke (Path API) → native fallback with resolved paths.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_execute.h"
#include "internal.h"
#include "../bootstrap.h"
#include "api.h"

static bool raidkon_fs_call_is_two_path(const char *internal)
{
	return strcmp(internal, "copy") == 0
		|| strcmp(internal, "rename") == 0
		|| strcmp(internal, "link") == 0
		|| strcmp(internal, "symlink") == 0;
}

static void raidkon_fs_call_resolve_path_slot(zval *arg)
{
	zend_string *mount;
	zend_string *stream;

	if (Z_TYPE_P(arg) != IS_STRING) {
		return;
	}

	mount = raidkon_fs_resolve_mount_path(Z_STR_P(arg));
	stream = raidkon_fs_resolve(mount);
	zend_string_release(mount);
	zval_ptr_dtor(arg);
	ZVAL_STR(arg, stream);
}

static void raidkon_fs_call_resolve_path_args(zval *args, uint32_t num_args, const char *internal)
{
	uint32_t slots = raidkon_fs_call_is_two_path(internal) ? 2 : 1;

	if (num_args < slots) {
		return;
	}
	for (uint32_t i = 0; i < slots; i++) {
		raidkon_fs_call_resolve_path_slot(&args[i]);
	}
}

static zend_result raidkon_fs_call_native(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	if (raidkon_unified_orig_call(internal, args, num_args, return_value)) {
		return SUCCESS;
	}

	return FAILURE;
}

static bool raidkon_fs_call_invoke_php_helper(
	const char *php_func,
	const char *internal,
	zval *orig_args,
	uint32_t num_args,
	zval *return_value
)
{
	zval func_zv;
	zval call_args[2];
	zend_result result;

	raidkon_unified_bootstrap_spl_classes_unless_bootstrapping();

	if (!zend_hash_str_exists(EG(function_table), php_func, strlen(php_func))) {
		return 0;
	}

	ZVAL_STRING(&call_args[0], internal);
	array_init(&call_args[1]);
	for (uint32_t i = 0; i < num_args; i++) {
		zval tmp;
		ZVAL_COPY(&tmp, &orig_args[i]);
		add_next_index_zval(&call_args[1], &tmp);
	}

	ZVAL_STRING(&func_zv, php_func);
	result = call_user_function(EG(function_table), NULL, &func_zv, return_value, 2, call_args);
	zval_ptr_dtor(&func_zv);
	zval_ptr_dtor(&call_args[0]);
	zval_ptr_dtor(&call_args[1]);

	return result == SUCCESS;
}

bool raidkon_fs_invoke(const char *internal, zval *args, uint32_t num_args, zval *return_value)
{
	zval orig_args[32];
	zval stack_args[32];
	uint32_t i;
	bool merge = internal && strcmp(internal, "glob") == 0;

	if (!internal || !return_value) {
		return 0;
	}

	if (num_args > 32) {
		return 0;
	}

	for (i = 0; i < num_args; i++) {
		ZVAL_COPY(&orig_args[i], &args[i]);
		ZVAL_COPY(&stack_args[i], &args[i]);
	}

	if (!raidkon_unified_fs_is_auxiliary(internal)) {
		if (merge) {
			if (raidkon_fs_call_invoke_php_helper(
				"raidkon_unified_fs_invoke_merge",
				internal,
				orig_args,
				num_args,
				return_value
			)) {
				for (i = 0; i < num_args; i++) {
					zval_ptr_dtor(&orig_args[i]);
					zval_ptr_dtor(&stack_args[i]);
				}
				return 1;
			}
		} else if (raidkon_fs_call_invoke_php_helper(
			"raidkon_unified_fs_invoke_start",
			internal,
			orig_args,
			num_args,
			return_value
		)) {
			for (i = 0; i < num_args; i++) {
				zval_ptr_dtor(&orig_args[i]);
				zval_ptr_dtor(&stack_args[i]);
			}
			return 1;
		}
	}

	raidkon_fs_call_resolve_path_args(stack_args, num_args, internal);

	if (raidkon_fs_call_native(internal, stack_args, num_args, return_value) == SUCCESS) {
		for (i = 0; i < num_args; i++) {
			zval_ptr_dtor(&stack_args[i]);
			zval_ptr_dtor(&orig_args[i]);
		}
		return 1;
	}

	for (i = 0; i < num_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
		zval_ptr_dtor(&orig_args[i]);
	}

	return 0;
}

bool raidkon_fs_invoke_present(const char *internal, zend_string *canonical, zval *return_value)
{
	zval args[1];

	if (!canonical) {
		return 0;
	}

	ZVAL_STR_COPY(&args[0], canonical);
	if (raidkon_fs_invoke(internal, args, 1, return_value)) {
		zval_ptr_dtor(&args[0]);
		return 1;
	}
	zval_ptr_dtor(&args[0]);

	return 0;
}

bool raidkon_fs_path_is_dir(const char *canonical)
{
	zval args[1];
	zval result;
	zend_string *canonical_zs;
	zend_string *mount;
	zend_string *stream;
	bool is_dir;

	if (!canonical) {
		return 0;
	}

	canonical_zs = zend_string_init(canonical, strlen(canonical), 0);
	mount = raidkon_fs_resolve_mount_path(canonical_zs);
	stream = raidkon_fs_resolve(mount);
	zend_string_release(mount);
	zend_string_release(canonical_zs);

	ZVAL_STR(&args[0], stream);
	if (!raidkon_unified_orig_call("is_dir", args, 1, &result)) {
		zval_ptr_dtor(&args[0]);
		return 0;
	}
	zval_ptr_dtor(&args[0]);

	is_dir = Z_TYPE(result) == IS_TRUE;
	zval_ptr_dtor(&result);

	return is_dir;
}
