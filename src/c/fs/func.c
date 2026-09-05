/*
 * raidkon_unified_file_* — forwarders to internal PHP filesystem functions.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "api.h"
#include "Zend/zend_execute.h"
#include "internal.h"
#include "manifest.h"

void raidkon_unified_file_forward_native_fallback(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal,
	uint32_t skip
)
{
	uint32_t num_args = ZEND_NUM_ARGS();

	if (raidkon_unified_fs_bind_try_intercept(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, skip)) {
		return;
	}

	raidkon_unified_fs_resolve_path_args(execute_data, skip, num_args, internal);

	if (skip > 0) {
		raidkon_unified_file_forward_zend_skip(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, skip);
		if (raidkon_unified_fs_func_returns_path(internal)) {
			raidkon_unified_fs_alias_present_zval(return_value);
		}
		return;
	}

	{
		zend_function *func = zend_hash_str_find_ptr(
			EG(function_table),
			internal,
			strlen(internal)
		);

		if (!func || func->type != ZEND_INTERNAL_FUNCTION) {
			RETURN_FALSE;
		}

		func->internal_function.handler(INTERNAL_FUNCTION_PARAM_PASSTHRU);
	}

	if (raidkon_unified_fs_func_returns_path(internal)) {
		raidkon_unified_fs_alias_present_zval(return_value);
	}
}

bool raidkon_unified_file_path_has_wrapper(const char *path, size_t path_len)
{
	const char *end = path + path_len;
	const char *p = path;

	while (p + 2 < end) {
		if (p[0] == ':' && p[1] == '/' && p[2] == '/') {
			return p > path;
		}
		p++;
	}

	return 0;
}

zend_result raidkon_unified_file_call_internal(const char *name, zval *return_value, uint32_t num_args, zval *args)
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

zend_result raidkon_unified_fs_alias_resolve_zstr_if_loaded(zend_string *path, zval *resolved)
{
	zend_string *result = raidkon_fs_resolve(path);

	ZVAL_STR(resolved, result);
	return SUCCESS;
}

zend_result raidkon_unified_fs_alias_resolve_zstr(zend_string *path, zval *resolved)
{
	return raidkon_unified_fs_alias_resolve_zstr_if_loaded(path, resolved);
}

void raidkon_unified_fs_alias_present_zval(zval *value)
{
	zval *element;
	zend_ulong num_key;
	zend_string *str_key;

	if (Z_TYPE_P(value) == IS_STRING) {
		zend_string *resolved = raidkon_fs_resolve(Z_STR_P(value));

		zval_ptr_dtor(value);
		ZVAL_STR(value, resolved);
		return;
	}

	if (Z_TYPE_P(value) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(value), num_key, str_key, element) {
		raidkon_unified_fs_alias_present_zval(element);
	} ZEND_HASH_FOREACH_END();
}

zend_result raidkon_unified_fs_resolve_mount_path_zstr(zend_string *path, zval *resolved)
{
	zend_string *result = raidkon_fs_resolve_mount_path(path);

	ZVAL_STR(resolved, result);
	return SUCCESS;
}

bool raidkon_unified_fs_is_auxiliary(const char *internal)
{
#define RAIDKON_UNIFIED_FS_AUX_CHECK(name) \
	if (strcmp(internal, #name) == 0) { \
		return 1; \
	}

	RAIDKON_UNIFIED_FILE_IO_AUXILIARY_FUNCS(RAIDKON_UNIFIED_FS_AUX_CHECK)
#undef RAIDKON_UNIFIED_FS_AUX_CHECK

	return 0;
}

bool raidkon_unified_fs_func_returns_path(const char *internal)
{
	return strcmp(internal, "realpath") == 0
		|| strcmp(internal, "getcwd") == 0
		|| strcmp(internal, "glob") == 0
		|| strcmp(internal, "pathinfo") == 0
		|| strcmp(internal, "readlink") == 0;
}

zend_result raidkon_unified_fs_invoke_zval(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	if (raidkon_fs_invoke(internal, args, num_args, return_value)) {
		if (raidkon_unified_fs_func_returns_path(internal)) {
			raidkon_unified_fs_alias_present_zval(return_value);
		}
		return SUCCESS;
	}

	return FAILURE;
}

zend_result raidkon_unified_fs_invoke_from_execute(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal
)
{
	uint32_t skip = 0;
	uint32_t num_args = ZEND_NUM_ARGS();
	zval stack_args[32];
	zend_result result;

	if (raidkon_unified_fs_entry(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, &skip)) {
		return SUCCESS;
	}

	if (num_args < skip) {
		RETVAL_FALSE;
		return FAILURE;
	}

	uint32_t fwd_args = num_args - skip;
	if (fwd_args > 32) {
		RETVAL_FALSE;
		return FAILURE;
	}

	for (uint32_t i = 0; i < fwd_args; i++) {
		ZVAL_COPY(&stack_args[i], ZEND_CALL_ARG(execute_data, skip + i + 1));
	}

	result = raidkon_unified_fs_invoke_zval(internal, stack_args, fwd_args, return_value);

	for (uint32_t i = 0; i < fwd_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}

	if (result == FAILURE) {
		RETVAL_FALSE;
		return FAILURE;
	}

	return SUCCESS;
}

bool raidkon_unified_fs_func_has_second_path_arg(const char *internal)
{
	return strcmp(internal, "copy") == 0
		|| strcmp(internal, "rename") == 0
		|| strcmp(internal, "link") == 0
		|| strcmp(internal, "symlink") == 0;
}

static bool raidkon_unified_fs_path_has_dot_segments(const char *path, size_t len)
{
	if (!path || len < 2) {
		return 0;
	}

	for (size_t i = 0; i + 1 < len; i++) {
		if (path[i] != '/') {
			continue;
		}
		if (path[i + 1] == '.') {
			return 1;
		}
	}

	return 0;
}

static void raidkon_unified_fs_collapse_mount_path_slot(zval *arg)
{
	zend_string *norm;

	if (Z_TYPE_P(arg) != IS_STRING || Z_STRLEN_P(arg) == 0) {
		return;
	}
	if (!raidkon_unified_fs_path_has_dot_segments(Z_STRVAL_P(arg), Z_STRLEN_P(arg))) {
		return;
	}

	norm = raidkon_fs_normalize_mount_path(Z_STR_P(arg));
	zval_ptr_dtor(arg);
	ZVAL_STR(arg, norm);
}

static void raidkon_unified_fs_resolve_path_slot(zval *arg)
{
	zval resolved;

	if (Z_TYPE_P(arg) != IS_STRING) {
		return;
	}
	if (Z_STRLEN_P(arg) == 0) {
		return;
	}
	if (raidkon_unified_fs_alias_resolve_zstr(Z_STR_P(arg), &resolved) == SUCCESS) {
		if (Z_TYPE(resolved) != IS_STRING) {
			zval_ptr_dtor(&resolved);
			return;
		}
		zval_ptr_dtor(arg);
		ZVAL_COPY_VALUE(arg, &resolved);
		ZVAL_UNDEF(&resolved);
	}

	raidkon_unified_fs_collapse_mount_path_slot(arg);
}

void raidkon_unified_fs_resolve_path_slots(zval *base, uint32_t path_slots)
{
	for (uint32_t i = 0; i < path_slots; i++) {
		raidkon_unified_fs_resolve_path_slot(&base[i]);
	}
}

void raidkon_unified_fs_resolve_path_args(
	zend_execute_data *execute_data,
	uint32_t skip,
	uint32_t num_args,
	const char *internal
)
{
	uint32_t path_slots = raidkon_unified_fs_func_has_second_path_arg(internal) ? 2 : 1;
	zval *base;

	if (num_args < skip + path_slots) {
		return;
	}

	base = ZEND_CALL_ARG(execute_data, skip + 1);
	raidkon_unified_fs_resolve_path_slots(base, path_slots);
}

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_glob, 0)
	ZEND_ARG_TYPE_INFO(0, pattern, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_realpath, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_chdir, 0)
	ZEND_ARG_TYPE_INFO(0, directory, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_getcwd, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_scandir, 0)
	ZEND_ARG_TYPE_INFO(0, directory, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, sorting_order, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, context, IS_UNDEF, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_is_file, 0)
	ZEND_ARG_TYPE_INFO(0, filename, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_is_dir, 0)
	ZEND_ARG_TYPE_INFO(0, filename, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_file_exists, 0)
	ZEND_ARG_TYPE_INFO(0, filename, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_fnmatch, 0)
	ZEND_ARG_TYPE_INFO(0, pattern, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, filename, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_file_pathinfo, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_file_glob)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "glob");
}

PHP_FUNCTION(raidkon_unified_file_realpath)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "realpath");
}

PHP_FUNCTION(raidkon_unified_file_chdir)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "chdir");
}

PHP_FUNCTION(raidkon_unified_file_getcwd)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "getcwd");
}

PHP_FUNCTION(raidkon_unified_file_scandir)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "scandir");
}

static bool raidkon_unified_fs_path_zv_is_falsy(zval *zv)
{
	return Z_TYPE_P(zv) == IS_FALSE || Z_TYPE_P(zv) == IS_NULL;
}

static void raidkon_unified_file_path_pipeline_forward(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *internal
)
{
	uint32_t skip = 0;

	if (raidkon_unified_fs_entry(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, &skip)) {
		return;
	}

	if (ZEND_NUM_ARGS() >= skip + 1U) {
		zval *filename_zv = ZEND_CALL_ARG(execute_data, skip + 1);

		if (raidkon_unified_fs_path_zv_is_falsy(filename_zv)) {
			RETURN_FALSE;
		}
	}

	if (raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal) == SUCCESS) {
		return;
	}

	raidkon_unified_file_forward_native_fallback(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, skip);
}

PHP_FUNCTION(raidkon_unified_file_is_file)
{
	raidkon_unified_file_path_pipeline_forward(INTERNAL_FUNCTION_PARAM_PASSTHRU, "is_file");
}

PHP_FUNCTION(raidkon_unified_file_is_dir)
{
	raidkon_unified_file_path_pipeline_forward(INTERNAL_FUNCTION_PARAM_PASSTHRU, "is_dir");
}

PHP_FUNCTION(raidkon_unified_file_file_exists)
{
	raidkon_unified_file_path_pipeline_forward(INTERNAL_FUNCTION_PARAM_PASSTHRU, "file_exists");
}

PHP_FUNCTION(raidkon_unified_file_fnmatch)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "fnmatch");
}

PHP_FUNCTION(raidkon_unified_file_pathinfo)
{
	raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, "pathinfo");
}

static const zend_function_entry raidkon_unified_file_functions[] = {
	RAIDKON_UNIFIED_FS_FE("glob", zif_raidkon_unified_file_glob, arginfo_raidkon_unified_file_glob)
	RAIDKON_UNIFIED_FS_FE("realpath", zif_raidkon_unified_file_realpath, arginfo_raidkon_unified_file_realpath)
	RAIDKON_UNIFIED_FS_FE("chdir", zif_raidkon_unified_file_chdir, arginfo_raidkon_unified_file_chdir)
	RAIDKON_UNIFIED_FS_FE("getcwd", zif_raidkon_unified_file_getcwd, arginfo_raidkon_unified_file_getcwd)
	RAIDKON_UNIFIED_FS_FE("scandir", zif_raidkon_unified_file_scandir, arginfo_raidkon_unified_file_scandir)
	RAIDKON_UNIFIED_FS_FE("is_file", zif_raidkon_unified_file_is_file, arginfo_raidkon_unified_file_is_file)
	RAIDKON_UNIFIED_FS_FE("is_dir", zif_raidkon_unified_file_is_dir, arginfo_raidkon_unified_file_is_dir)
	RAIDKON_UNIFIED_FS_FE("file_exists", zif_raidkon_unified_file_file_exists, arginfo_raidkon_unified_file_file_exists)
	RAIDKON_UNIFIED_FS_FE("fnmatch", zif_raidkon_unified_file_fnmatch, arginfo_raidkon_unified_file_fnmatch)
	RAIDKON_UNIFIED_FS_FE("pathinfo", zif_raidkon_unified_file_pathinfo, arginfo_raidkon_unified_file_pathinfo)
	ZEND_FE_END
};

void raidkon_unified_file_register_functions(void)
{
	/* polyfill\\fs\\* — PHP inc/polyfill/fs/func.inc (bootstrap), не C ZEND_RAW_FENTRY */
}
