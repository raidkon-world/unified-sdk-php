/*
 * C polyfill builtins: dispatch, func, InvokeMeta bootstrap (late_minit).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_API.h"
#include "Zend/zend_execute.h"
#include "Zend/zend_interfaces.h"
#include "internal.h"
#include "invoke_meta.h"
#include "api.h"
#include "../bootstrap.h"
#include "../spl/fs/fs.h"

#define RAIDKON_POLYFILL_FS_NS "raidkon\\unified\\polyfill\\fs"

static zend_class_entry *raidkon_fs_invoke_meta_ce;

bool raidkon_unified_fs_entity_polyfill_ready(void)
{
	zend_string *name;
	zend_class_entry *ce;
	zend_function *fn;

	if (!raidkon_fs_entity_ce) {
		return 0;
	}

	name = zend_string_init("raidkon\\unified\\fs\\Entity", sizeof("raidkon\\unified\\fs\\Entity") - 1, 0);
	ce = zend_lookup_class(name);
	zend_string_release(name);
	if (!ce) {
		return 0;
	}

	fn = zend_hash_str_find_ptr(&ce->function_table, "isfile", sizeof("isfile") - 1);

	return fn != NULL;
}

static zend_class_entry *raidkon_unified_fs_lookup_invoke_meta_ce(void)
{
	zend_string *name;
	zend_class_entry *ce;

	if (raidkon_fs_invoke_meta_ce) {
		return raidkon_fs_invoke_meta_ce;
	}

	name = zend_string_init(
		RAIDKON_POLYFILL_FS_NS "\\InvokeMeta",
		sizeof(RAIDKON_POLYFILL_FS_NS "\\InvokeMeta") - 1,
		0
	);
	ce = zend_lookup_class(name);
	zend_string_release(name);
	if (ce) {
		raidkon_fs_invoke_meta_ce = ce;
	}

	return ce;
}

zend_result raidkon_unified_fs_invoke_meta_forward_zval(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value,
	bool falsy_path_returns_false
)
{
	if (!internal || !return_value || num_args > 32) {
		return FAILURE;
	}

	if (raidkon_unified_file_spl_is_bootstrapping()) {
		return FAILURE;
	}

	if (
		falsy_path_returns_false
		&& num_args > 0
		&& (Z_TYPE(args[0]) == IS_FALSE || Z_TYPE(args[0]) == IS_NULL)
	) {
		ZVAL_FALSE(return_value);
		return SUCCESS;
	}

	if (raidkon_fs_invoke_meta_dispatch_c(internal, args, num_args, return_value, falsy_path_returns_false)) {
		if (raidkon_unified_fs_func_returns_path(internal)) {
			raidkon_unified_fs_alias_present_zval(return_value);
		}
		return SUCCESS;
	}

	if (raidkon_fs_invoke_native_pipeline(internal, args, num_args, return_value)) {
		if (raidkon_unified_fs_func_returns_path(internal)) {
			raidkon_unified_fs_alias_present_zval(return_value);
		}
		return SUCCESS;
	}

	return FAILURE;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_invoke_dispatch, 0, 2, IS_MIXED, 1)
	ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, args, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

static PHP_FUNCTION(raidkon_unified_fs_invoke_start)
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
			RETURN_FALSE;
		}
		ZVAL_COPY(&stack_args[num_args], item);
		num_args++;
	} ZEND_HASH_FOREACH_END();

	if (raidkon_unified_fs_invoke_meta_forward_zval(
		ZSTR_VAL(internal),
		stack_args,
		num_args,
		return_value,
		0
	) == FAILURE) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&stack_args[i]);
		}
		RETURN_FALSE;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}
}

static PHP_FUNCTION(raidkon_unified_fs_invoke_merge)
{
	zif_raidkon_unified_fs_invoke_start(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_polyfill_fs_variadic, 0, 0, 0)
ZEND_END_ARG_INFO()

#define RAIDKON_POLYFILL_FS_FORWARD(name, falsy) \
	static PHP_FUNCTION(raidkon_polyfill_fs_##name) \
	{ \
		zval stack_args[32]; \
		zval ret_buf; \
		uint32_t num_args = (uint32_t) ZEND_NUM_ARGS(); \
		uint32_t i; \
		if (num_args > 32) { \
			RETURN_FALSE; \
		} \
		for (i = 0; i < num_args; i++) { \
			ZVAL_COPY(&stack_args[i], ZEND_CALL_ARG(execute_data, i + 1)); \
		} \
		ZVAL_NULL(&ret_buf); \
		if (raidkon_unified_fs_invoke_meta_forward_zval( \
			#name, \
			stack_args, \
			num_args, \
			&ret_buf, \
			(falsy) \
		) == FAILURE) { \
			for (i = 0; i < num_args; i++) { \
				zval_ptr_dtor(&stack_args[i]); \
			} \
			zval_ptr_dtor(&ret_buf); \
			RETURN_FALSE; \
		} \
		for (i = 0; i < num_args; i++) { \
			zval_ptr_dtor(&stack_args[i]); \
		} \
		RETVAL_ZVAL(&ret_buf, 1, 1); \
	}

RAIDKON_POLYFILL_FS_FORWARD(fopen, 0)
RAIDKON_POLYFILL_FS_FORWARD(glob, 0)
RAIDKON_POLYFILL_FS_FORWARD(realpath, 0)
RAIDKON_POLYFILL_FS_FORWARD(chdir, 0)
RAIDKON_POLYFILL_FS_FORWARD(getcwd, 0)
RAIDKON_POLYFILL_FS_FORWARD(scandir, 0)
RAIDKON_POLYFILL_FS_FORWARD(is_file, 1)
RAIDKON_POLYFILL_FS_FORWARD(is_dir, 1)
RAIDKON_POLYFILL_FS_FORWARD(file_exists, 1)
RAIDKON_POLYFILL_FS_FORWARD(pathinfo, 0)
RAIDKON_POLYFILL_FS_FORWARD(file_get_contents, 0)
RAIDKON_POLYFILL_FS_FORWARD(file, 0)
RAIDKON_POLYFILL_FS_FORWARD(readfile, 0)
RAIDKON_POLYFILL_FS_FORWARD(highlight_file, 0)
RAIDKON_POLYFILL_FS_FORWARD(show_source, 0)
RAIDKON_POLYFILL_FS_FORWARD(stat, 0)
RAIDKON_POLYFILL_FS_FORWARD(lstat, 0)
RAIDKON_POLYFILL_FS_FORWARD(filesize, 0)
RAIDKON_POLYFILL_FS_FORWARD(filetype, 0)
RAIDKON_POLYFILL_FS_FORWARD(filemtime, 1)
RAIDKON_POLYFILL_FS_FORWARD(fileatime, 0)
RAIDKON_POLYFILL_FS_FORWARD(filectime, 0)
RAIDKON_POLYFILL_FS_FORWARD(fileperms, 0)
RAIDKON_POLYFILL_FS_FORWARD(fileowner, 0)
RAIDKON_POLYFILL_FS_FORWARD(filegroup, 0)
RAIDKON_POLYFILL_FS_FORWARD(fileinode, 0)
RAIDKON_POLYFILL_FS_FORWARD(is_link, 0)
RAIDKON_POLYFILL_FS_FORWARD(readlink, 0)
RAIDKON_POLYFILL_FS_FORWARD(linkinfo, 0)
RAIDKON_POLYFILL_FS_FORWARD(is_readable, 0)
RAIDKON_POLYFILL_FS_FORWARD(is_writable, 0)
RAIDKON_POLYFILL_FS_FORWARD(is_executable, 0)
RAIDKON_POLYFILL_FS_FORWARD(disk_free_space, 0)
RAIDKON_POLYFILL_FS_FORWARD(diskfreespace, 0)
RAIDKON_POLYFILL_FS_FORWARD(disk_total_space, 0)
RAIDKON_POLYFILL_FS_FORWARD(dir, 0)
RAIDKON_POLYFILL_FS_FORWARD(opendir, 0)
RAIDKON_POLYFILL_FS_FORWARD(readdir, 0)
RAIDKON_POLYFILL_FS_FORWARD(closedir, 0)
RAIDKON_POLYFILL_FS_FORWARD(rewinddir, 0)
RAIDKON_POLYFILL_FS_FORWARD(mime_content_type, 0)
RAIDKON_POLYFILL_FS_FORWARD(file_put_contents, 0)
RAIDKON_POLYFILL_FS_FORWARD(chroot, 0)
RAIDKON_POLYFILL_FS_FORWARD(mkdir, 0)
RAIDKON_POLYFILL_FS_FORWARD(rmdir, 0)
RAIDKON_POLYFILL_FS_FORWARD(unlink, 0)
RAIDKON_POLYFILL_FS_FORWARD(rename, 0)
RAIDKON_POLYFILL_FS_FORWARD(copy, 0)
RAIDKON_POLYFILL_FS_FORWARD(link, 0)
RAIDKON_POLYFILL_FS_FORWARD(symlink, 0)
RAIDKON_POLYFILL_FS_FORWARD(touch, 0)
RAIDKON_POLYFILL_FS_FORWARD(chmod, 0)
RAIDKON_POLYFILL_FS_FORWARD(chown, 0)
RAIDKON_POLYFILL_FS_FORWARD(chgrp, 0)
RAIDKON_POLYFILL_FS_FORWARD(tempnam, 0)

#undef RAIDKON_POLYFILL_FS_FORWARD

static PHP_FUNCTION(raidkon_polyfill_fs_statInfoToArray)
{
	zval *stat;
	zval ret;
	const char *keys[] = {
		"dev", "ino", "mode", "nlink", "uid", "gid", "rdev", "size",
		"atime", "mtime", "ctime", "blksize", "blocks",
	};
	const char *methods[] = {
		"getDev", "getIno", "getMode", "getNlink", "getUid", "getGid", "getRdev", "getSize",
		"getAtime", "getMtime", "getCtime", "getBlksize", "getBlocks",
	};

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(stat)
	ZEND_PARSE_PARAMETERS_END();

	array_init(return_value);
	for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		if (!zend_call_method_with_0_params(
			Z_OBJ_P(stat),
			Z_OBJCE_P(stat),
			NULL,
			methods[i],
			&ret
		)) {
			zval_ptr_dtor(return_value);
			RETURN_FALSE;
		}
		if (EG(exception)) {
			zval_ptr_dtor(&ret);
			zval_ptr_dtor(return_value);
			RETURN_FALSE;
		}
		add_assoc_zval(return_value, keys[i], &ret);
	}
}

static zend_long raidkon_fs_polyfill_stat_arr_long(zval *arr, const char *name, int idx)
{
	zval *zv = zend_hash_str_find(Z_ARRVAL_P(arr), name, strlen(name));

	if (!zv) {
		zv = zend_hash_index_find(Z_ARRVAL_P(arr), idx);
	}
	if (!zv) {
		return 0;
	}

	return zval_get_long(zv);
}

static PHP_FUNCTION(raidkon_polyfill_fs_statInfoFromArray)
{
	zval *stat_arr;
	zend_string *stat_info_class;
	zend_class_entry *ce;
	zend_function *ctor;
	zval argv[13];
	uint32_t i;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY(stat_arr)
	ZEND_PARSE_PARAMETERS_END();

	stat_info_class = zend_string_init(
		"raidkon\\unified\\fs\\StatInfo",
		sizeof("raidkon\\unified\\fs\\StatInfo") - 1,
		0
	);
	ce = zend_lookup_class(stat_info_class);
	zend_string_release(stat_info_class);
	if (!ce) {
		RETURN_FALSE;
	}

	ctor = zend_hash_str_find_ptr(&ce->function_table, ZEND_CONSTRUCTOR_FUNC_NAME, strlen(ZEND_CONSTRUCTOR_FUNC_NAME));
	if (!ctor) {
		RETURN_FALSE;
	}

	ZVAL_LONG(&argv[0], raidkon_fs_polyfill_stat_arr_long(stat_arr, "dev", 0));
	ZVAL_LONG(&argv[1], raidkon_fs_polyfill_stat_arr_long(stat_arr, "ino", 1));
	ZVAL_LONG(&argv[2], raidkon_fs_polyfill_stat_arr_long(stat_arr, "mode", 2));
	ZVAL_LONG(&argv[3], raidkon_fs_polyfill_stat_arr_long(stat_arr, "nlink", 3));
	ZVAL_LONG(&argv[4], raidkon_fs_polyfill_stat_arr_long(stat_arr, "uid", 4));
	ZVAL_LONG(&argv[5], raidkon_fs_polyfill_stat_arr_long(stat_arr, "gid", 5));
	ZVAL_LONG(&argv[6], raidkon_fs_polyfill_stat_arr_long(stat_arr, "rdev", 6));
	ZVAL_LONG(&argv[7], raidkon_fs_polyfill_stat_arr_long(stat_arr, "size", 7));
	ZVAL_LONG(&argv[8], raidkon_fs_polyfill_stat_arr_long(stat_arr, "atime", 8));
	ZVAL_LONG(&argv[9], raidkon_fs_polyfill_stat_arr_long(stat_arr, "mtime", 9));
	ZVAL_LONG(&argv[10], raidkon_fs_polyfill_stat_arr_long(stat_arr, "ctime", 10));
	ZVAL_LONG(&argv[11], raidkon_fs_polyfill_stat_arr_long(stat_arr, "blksize", 11));
	ZVAL_LONG(&argv[12], raidkon_fs_polyfill_stat_arr_long(stat_arr, "blocks", 12));

	object_init_ex(return_value, ce);
	zend_call_known_function(ctor, Z_OBJ_P(return_value), ce, NULL, 13, argv, NULL);
	for (i = 0; i < 13; i++) {
		zval_ptr_dtor(&argv[i]);
	}
	if (EG(exception)) {
		zval_ptr_dtor(return_value);
		RETURN_FALSE;
	}
}

#define RAIDKON_POLYFILL_FS_FE(name, handler) \
	ZEND_NS_NAMED_FE(RAIDKON_POLYFILL_FS_NS, name, handler, arginfo_raidkon_polyfill_fs_variadic)

static const zend_function_entry raidkon_unified_fs_polyfill_dispatch_functions[] = {
	ZEND_FE(raidkon_unified_fs_invoke_start, arginfo_raidkon_unified_fs_invoke_dispatch)
	ZEND_FE(raidkon_unified_fs_invoke_merge, arginfo_raidkon_unified_fs_invoke_dispatch)
	ZEND_FE_END
};

static const zend_function_entry raidkon_unified_fs_polyfill_builtin_functions[] = {
	RAIDKON_POLYFILL_FS_FE(glob, zif_raidkon_polyfill_fs_glob)
	RAIDKON_POLYFILL_FS_FE(realpath, zif_raidkon_polyfill_fs_realpath)
	RAIDKON_POLYFILL_FS_FE(chdir, zif_raidkon_polyfill_fs_chdir)
	RAIDKON_POLYFILL_FS_FE(getcwd, zif_raidkon_polyfill_fs_getcwd)
	RAIDKON_POLYFILL_FS_FE(scandir, zif_raidkon_polyfill_fs_scandir)
	RAIDKON_POLYFILL_FS_FE(is_file, zif_raidkon_polyfill_fs_is_file)
	RAIDKON_POLYFILL_FS_FE(is_dir, zif_raidkon_polyfill_fs_is_dir)
	RAIDKON_POLYFILL_FS_FE(file_exists, zif_raidkon_polyfill_fs_file_exists)
	RAIDKON_POLYFILL_FS_FE(pathinfo, zif_raidkon_polyfill_fs_pathinfo)
	RAIDKON_POLYFILL_FS_FE(file_get_contents, zif_raidkon_polyfill_fs_file_get_contents)
	RAIDKON_POLYFILL_FS_FE(file, zif_raidkon_polyfill_fs_file)
	RAIDKON_POLYFILL_FS_FE(readfile, zif_raidkon_polyfill_fs_readfile)
	RAIDKON_POLYFILL_FS_FE(highlight_file, zif_raidkon_polyfill_fs_highlight_file)
	RAIDKON_POLYFILL_FS_FE(show_source, zif_raidkon_polyfill_fs_show_source)
	RAIDKON_POLYFILL_FS_FE(fopen, zif_raidkon_polyfill_fs_fopen)
	RAIDKON_POLYFILL_FS_FE(stat, zif_raidkon_polyfill_fs_stat)
	RAIDKON_POLYFILL_FS_FE(lstat, zif_raidkon_polyfill_fs_lstat)
	RAIDKON_POLYFILL_FS_FE(filesize, zif_raidkon_polyfill_fs_filesize)
	RAIDKON_POLYFILL_FS_FE(filetype, zif_raidkon_polyfill_fs_filetype)
	RAIDKON_POLYFILL_FS_FE(filemtime, zif_raidkon_polyfill_fs_filemtime)
	RAIDKON_POLYFILL_FS_FE(fileatime, zif_raidkon_polyfill_fs_fileatime)
	RAIDKON_POLYFILL_FS_FE(filectime, zif_raidkon_polyfill_fs_filectime)
	RAIDKON_POLYFILL_FS_FE(fileperms, zif_raidkon_polyfill_fs_fileperms)
	RAIDKON_POLYFILL_FS_FE(fileowner, zif_raidkon_polyfill_fs_fileowner)
	RAIDKON_POLYFILL_FS_FE(filegroup, zif_raidkon_polyfill_fs_filegroup)
	RAIDKON_POLYFILL_FS_FE(fileinode, zif_raidkon_polyfill_fs_fileinode)
	RAIDKON_POLYFILL_FS_FE(is_link, zif_raidkon_polyfill_fs_is_link)
	RAIDKON_POLYFILL_FS_FE(readlink, zif_raidkon_polyfill_fs_readlink)
	RAIDKON_POLYFILL_FS_FE(linkinfo, zif_raidkon_polyfill_fs_linkinfo)
	RAIDKON_POLYFILL_FS_FE(is_readable, zif_raidkon_polyfill_fs_is_readable)
	RAIDKON_POLYFILL_FS_FE(is_writable, zif_raidkon_polyfill_fs_is_writable)
	RAIDKON_POLYFILL_FS_FE(is_executable, zif_raidkon_polyfill_fs_is_executable)
	RAIDKON_POLYFILL_FS_FE(disk_free_space, zif_raidkon_polyfill_fs_disk_free_space)
	RAIDKON_POLYFILL_FS_FE(diskfreespace, zif_raidkon_polyfill_fs_diskfreespace)
	RAIDKON_POLYFILL_FS_FE(disk_total_space, zif_raidkon_polyfill_fs_disk_total_space)
	RAIDKON_POLYFILL_FS_FE(dir, zif_raidkon_polyfill_fs_dir)
	RAIDKON_POLYFILL_FS_FE(opendir, zif_raidkon_polyfill_fs_opendir)
	RAIDKON_POLYFILL_FS_FE(readdir, zif_raidkon_polyfill_fs_readdir)
	RAIDKON_POLYFILL_FS_FE(closedir, zif_raidkon_polyfill_fs_closedir)
	RAIDKON_POLYFILL_FS_FE(rewinddir, zif_raidkon_polyfill_fs_rewinddir)
	RAIDKON_POLYFILL_FS_FE(mime_content_type, zif_raidkon_polyfill_fs_mime_content_type)
	RAIDKON_POLYFILL_FS_FE(file_put_contents, zif_raidkon_polyfill_fs_file_put_contents)
	RAIDKON_POLYFILL_FS_FE(chroot, zif_raidkon_polyfill_fs_chroot)
	RAIDKON_POLYFILL_FS_FE(mkdir, zif_raidkon_polyfill_fs_mkdir)
	RAIDKON_POLYFILL_FS_FE(rmdir, zif_raidkon_polyfill_fs_rmdir)
	RAIDKON_POLYFILL_FS_FE(unlink, zif_raidkon_polyfill_fs_unlink)
	RAIDKON_POLYFILL_FS_FE(rename, zif_raidkon_polyfill_fs_rename)
	RAIDKON_POLYFILL_FS_FE(copy, zif_raidkon_polyfill_fs_copy)
	RAIDKON_POLYFILL_FS_FE(link, zif_raidkon_polyfill_fs_link)
	RAIDKON_POLYFILL_FS_FE(symlink, zif_raidkon_polyfill_fs_symlink)
	RAIDKON_POLYFILL_FS_FE(touch, zif_raidkon_polyfill_fs_touch)
	RAIDKON_POLYFILL_FS_FE(chmod, zif_raidkon_polyfill_fs_chmod)
	RAIDKON_POLYFILL_FS_FE(chown, zif_raidkon_polyfill_fs_chown)
	RAIDKON_POLYFILL_FS_FE(chgrp, zif_raidkon_polyfill_fs_chgrp)
	RAIDKON_POLYFILL_FS_FE(tempnam, zif_raidkon_polyfill_fs_tempnam)
	RAIDKON_POLYFILL_FS_FE(statInfoToArray, zif_raidkon_polyfill_fs_statInfoToArray)
	RAIDKON_POLYFILL_FS_FE(statInfoFromArray, zif_raidkon_polyfill_fs_statInfoFromArray)
	ZEND_FE_END
};

void raidkon_unified_fs_polyfill_builtin_minit(void)
{
	zend_register_functions(NULL, raidkon_unified_fs_polyfill_dispatch_functions, NULL, MODULE_PERSISTENT);
	zend_register_functions(NULL, raidkon_unified_fs_polyfill_builtin_functions, NULL, MODULE_PERSISTENT);
}

void raidkon_unified_fs_polyfill_builtin_mshutdown(void)
{
	/* MODULE_PERSISTENT polyfill builtins: не unregister при process exit —
	 * zend_unregister_functions освобождает arginfo из static tables и может
	 * повредить heap, если MINIT уже затронул interned strings (см. enum fix). */
	raidkon_fs_invoke_meta_ce = NULL;
}

static PHP_METHOD(InvokeMeta, forward)
{
	zend_string *internal;
	zval *args_array;
	bool falsy_path_returns_false = 0;
	zval stack_args[32];
	uint32_t num_args = 0;
	zend_ulong idx;
	zend_string *key;
	zval *item;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(internal)
		Z_PARAM_ARRAY(args_array)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(falsy_path_returns_false)
	ZEND_PARSE_PARAMETERS_END();

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(args_array), idx, key, item) {
		if (num_args >= 32) {
			RETURN_FALSE;
		}
		ZVAL_COPY(&stack_args[num_args], item);
		num_args++;
	} ZEND_HASH_FOREACH_END();

	if (raidkon_fs_invoke_meta_dispatch_c(
		ZSTR_VAL(internal),
		stack_args,
		num_args,
		return_value,
		falsy_path_returns_false
	)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&stack_args[i]);
		}
		return;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}

	if (raidkon_fs_invoke_native_pipeline(ZSTR_VAL(internal), stack_args, num_args, return_value)) {
		return;
	}

	RETURN_FALSE;
}

void raidkon_unified_fs_polyfill_late_minit(void)
{
	zend_class_entry ce;

	if (raidkon_fs_invoke_meta_ce) {
		return;
	}

	ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_invoke_meta_forward, 0, 2, IS_MIXED, 1)
		ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
		ZEND_ARG_TYPE_INFO(0, args, IS_ARRAY, 0)
		ZEND_ARG_TYPE_INFO(0, falsyPathReturnsFalse, _IS_BOOL, 0)
	ZEND_END_ARG_INFO()

	static const zend_function_entry invoke_meta_methods[] = {
		PHP_ME(InvokeMeta, forward, arginfo_invoke_meta_forward, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
		ZEND_FE_END
	};

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "InvokeMeta", invoke_meta_methods);
	raidkon_fs_invoke_meta_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}
