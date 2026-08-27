/*
 * C port of raidkon\unified\fs\RegistryFilesInit::apply — tree bootstrap from RegistryFilesInterface.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "registry_files_init.h"
#include "../spl/fs/fs.h"
#include "../raidkon_php_compat.h"
#include "Zend/zend_API.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_exceptions.h"
#include <string.h>

static void raidkon_fs_registry_files_init_make_dir_option(zval *out, zend_long permissions)
{
	object_init_ex(out, raidkon_fs_dir_option_ce);
	zend_update_property_long(raidkon_fs_dir_option_ce, Z_OBJ_P(out), ZEND_STRL("permissions"), permissions);
}

static zend_string *raidkon_fs_registry_files_init_join_path(const char *root, const char *rel)
{
	while (*rel == '/') {
		rel++;
	}

	size_t root_len = strlen(root);
	size_t rel_len = strlen(rel);
	zend_string *joined = zend_string_alloc(root_len + 1 + rel_len, 0);

	memcpy(ZSTR_VAL(joined), root, root_len);
	ZSTR_VAL(joined)[root_len] = '/';
	if (rel_len > 0) {
		memcpy(ZSTR_VAL(joined) + root_len + 1, rel, rel_len);
	}
	ZSTR_VAL(joined)[root_len + 1 + rel_len] = '\0';
	ZSTR_LEN(joined) = root_len + 1 + rel_len;

	return joined;
}

static zend_result raidkon_fs_registry_files_init_call_void_1(
	zend_object *obj,
	const char *method,
	zval *arg0
)
{
	zval ret;

	raidkon_zend_call_method_with_1_params(obj, obj->ce, NULL, method, &ret, arg0);
	zval_ptr_dtor(&ret);
	if (EG(exception)) {
		return FAILURE;
	}

	return SUCCESS;
}

static zend_result raidkon_fs_registry_files_init_call_void_2(
	zend_object *obj,
	const char *method,
	zval *arg0,
	zval *arg1
)
{
	zval ret;

	raidkon_zend_call_method_with_2_params(obj, obj->ce, NULL, method, &ret, arg0, arg1);
	zval_ptr_dtor(&ret);
	if (EG(exception)) {
		return FAILURE;
	}

	return SUCCESS;
}

static zend_result raidkon_fs_registry_files_init_init_root(zend_object *fs, const char *root)
{
	zval root_zv, dir_opt, uid_zv, gid_zv;

	ZVAL_STRING(&root_zv, root);
	raidkon_fs_registry_files_init_make_dir_option(&dir_opt, 0755);
	if (raidkon_fs_registry_files_init_call_void_2(fs, "mkdir", &root_zv, &dir_opt) == FAILURE) {
		zval_ptr_dtor(&root_zv);
		zval_ptr_dtor(&dir_opt);
		return FAILURE;
	}
	zval_ptr_dtor(&dir_opt);

	ZVAL_LONG(&uid_zv, 0);
	if (raidkon_fs_registry_files_init_call_void_2(fs, "setChown", &root_zv, &uid_zv) == FAILURE) {
		zval_ptr_dtor(&root_zv);
		return FAILURE;
	}
	ZVAL_LONG(&gid_zv, 0);
	if (raidkon_fs_registry_files_init_call_void_2(fs, "setChgrp", &root_zv, &gid_zv) == FAILURE) {
		zval_ptr_dtor(&root_zv);
		return FAILURE;
	}
	zval_ptr_dtor(&root_zv);

	return SUCCESS;
}

static zend_result raidkon_fs_registry_files_init_apply_entry(zend_object *fs, zval *entry_zv)
{
	zval path_zv, uid_zv, gid_zv, mode_zv, is_dir_zv, empty_zv, dir_opt, entry_path_zv;
	zend_string *entry_path;
	zend_long uid, gid, mode;
	bool is_dir;

	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getPath", &path_zv
	);
	if (EG(exception) || Z_TYPE(path_zv) != IS_STRING) {
		zval_ptr_dtor(&path_zv);
		return FAILURE;
	}

	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getUid", &uid_zv
	);
	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getGid", &gid_zv
	);
	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getMode", &mode_zv
	);
	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "isDir", &is_dir_zv
	);
	if (EG(exception)
		|| Z_TYPE(uid_zv) != IS_LONG
		|| Z_TYPE(gid_zv) != IS_LONG
		|| Z_TYPE(mode_zv) != IS_LONG) {
		zval_ptr_dtor(&path_zv);
		zval_ptr_dtor(&uid_zv);
		zval_ptr_dtor(&gid_zv);
		zval_ptr_dtor(&mode_zv);
		zval_ptr_dtor(&is_dir_zv);
		return FAILURE;
	}

	uid = Z_LVAL(uid_zv);
	gid = Z_LVAL(gid_zv);
	mode = Z_LVAL(mode_zv) & 07777;
	is_dir = zend_is_true(&is_dir_zv);
	zval_ptr_dtor(&is_dir_zv);

	{
		zval root_zv, ret;
		raidkon_zend_call_method_with_0_params(fs, fs->ce, NULL, "getRootDir", &root_zv);
		if (EG(exception) || Z_TYPE(root_zv) != IS_STRING) {
			zval_ptr_dtor(&path_zv);
			zval_ptr_dtor(&uid_zv);
			zval_ptr_dtor(&gid_zv);
			zval_ptr_dtor(&mode_zv);
			zval_ptr_dtor(&root_zv);
			return FAILURE;
		}
		entry_path = raidkon_fs_registry_files_init_join_path(Z_STRVAL(root_zv), Z_STRVAL(path_zv));
		zval_ptr_dtor(&root_zv);
	}
	zval_ptr_dtor(&path_zv);

	ZVAL_STR(&entry_path_zv, entry_path);
	zend_string_release(entry_path);

	if (is_dir) {
		raidkon_fs_registry_files_init_make_dir_option(&dir_opt, mode);
		if (raidkon_fs_registry_files_init_call_void_2(fs, "mkdir", &entry_path_zv, &dir_opt) == FAILURE) {
			zval_ptr_dtor(&entry_path_zv);
			zval_ptr_dtor(&dir_opt);
			zval_ptr_dtor(&uid_zv);
			zval_ptr_dtor(&gid_zv);
			zval_ptr_dtor(&mode_zv);
			return FAILURE;
		}
		zval_ptr_dtor(&dir_opt);
	} else {
		ZVAL_EMPTY_STRING(&empty_zv);
		if (raidkon_fs_registry_files_init_call_void_2(fs, "putContent", &entry_path_zv, &empty_zv) == FAILURE) {
			zval_ptr_dtor(&entry_path_zv);
			zval_ptr_dtor(&empty_zv);
			zval_ptr_dtor(&uid_zv);
			zval_ptr_dtor(&gid_zv);
			zval_ptr_dtor(&mode_zv);
			return FAILURE;
		}
		zval_ptr_dtor(&empty_zv);
	}

	ZVAL_LONG(&mode_zv, mode);
	if (raidkon_fs_registry_files_init_call_void_2(fs, "setChmod", &entry_path_zv, &mode_zv) == FAILURE) {
		zval_ptr_dtor(&entry_path_zv);
		zval_ptr_dtor(&uid_zv);
		zval_ptr_dtor(&gid_zv);
		zval_ptr_dtor(&mode_zv);
		return FAILURE;
	}
	if (raidkon_fs_registry_files_init_call_void_2(fs, "setChown", &entry_path_zv, &uid_zv) == FAILURE) {
		zval_ptr_dtor(&entry_path_zv);
		zval_ptr_dtor(&uid_zv);
		zval_ptr_dtor(&gid_zv);
		zval_ptr_dtor(&mode_zv);
		return FAILURE;
	}
	if (raidkon_fs_registry_files_init_call_void_2(fs, "setChgrp", &entry_path_zv, &gid_zv) == FAILURE) {
		zval_ptr_dtor(&entry_path_zv);
		zval_ptr_dtor(&uid_zv);
		zval_ptr_dtor(&gid_zv);
		zval_ptr_dtor(&mode_zv);
		return FAILURE;
	}

	zval_ptr_dtor(&entry_path_zv);
	zval_ptr_dtor(&uid_zv);
	zval_ptr_dtor(&gid_zv);
	zval_ptr_dtor(&mode_zv);

	return SUCCESS;
}

zend_result raidkon_fs_registry_files_init_apply(zend_object *fs, zval *registry)
{
	zval root_zv, entries_zv, *entry_zv;

	if (!fs || !registry || Z_TYPE_P(registry) != IS_OBJECT) {
		return FAILURE;
	}

	raidkon_zend_call_method_with_0_params(fs, fs->ce, NULL, "getRootDir", &root_zv);
	if (EG(exception) || Z_TYPE(root_zv) != IS_STRING) {
		zval_ptr_dtor(&root_zv);
		return FAILURE;
	}

	if (raidkon_fs_registry_files_init_init_root(fs, Z_STRVAL(root_zv)) == FAILURE) {
		zval_ptr_dtor(&root_zv);
		return FAILURE;
	}
	zval_ptr_dtor(&root_zv);

	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(registry), Z_OBJCE_P(registry), NULL, "all", &entries_zv
	);
	if (EG(exception) || Z_TYPE(entries_zv) != IS_ARRAY) {
		zval_ptr_dtor(&entries_zv);
		return FAILURE;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(entries_zv), entry_zv) {
		if (Z_TYPE_P(entry_zv) != IS_OBJECT) {
			continue;
		}
		if (raidkon_fs_registry_files_init_apply_entry(fs, entry_zv) == FAILURE) {
			zval_ptr_dtor(&entries_zv);
			return FAILURE;
		}
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(&entries_zv);

	return SUCCESS;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_registry_files_init_apply, 0, 2, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, fs, raidkon\\unified\\fs\\interfaces\\FsInterface, 0)
	ZEND_ARG_OBJ_INFO(0, registry, raidkon\\unified\\fs\\interfaces\\RegistryFilesInterface, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_fs_registry_files_init_apply)
{
	zval *fs_zv, *registry_zv;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT(fs_zv)
		Z_PARAM_OBJECT(registry_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_fs_registry_files_init_apply(Z_OBJ_P(fs_zv), registry_zv) == FAILURE) {
		RETURN_THROWS();
	}
}

static const zend_function_entry raidkon_fs_registry_files_init_functions[] = {
	ZEND_FE(raidkon_unified_fs_registry_files_init_apply, arginfo_raidkon_unified_fs_registry_files_init_apply)
	ZEND_FE_END
};

void raidkon_fs_registry_files_init_register_functions(void)
{
	zend_register_functions(NULL, raidkon_fs_registry_files_init_functions, NULL, MODULE_PERSISTENT);
}
