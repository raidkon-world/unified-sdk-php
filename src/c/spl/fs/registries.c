#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"
#include "../../fs/api.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_alias_registry_ce;
zend_class_entry *raidkon_fs_fs_registry_ce;

PHP_METHOD(AliasRegistry, register)
{
	zend_string *mount;
	zval *dest;
	zend_bool replace = 1;
	zend_string *default_stream = NULL;
	zval args[4];

	ZEND_PARSE_PARAMETERS_START(2, 4)
		Z_PARAM_STR(mount)
		Z_PARAM_ZVAL(dest)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(replace)
		Z_PARAM_STR_OR_NULL(default_stream)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], mount);
	ZVAL_COPY(&args[1], dest);
	ZVAL_BOOL(&args[2], replace);
	if (default_stream) {
		ZVAL_STR_COPY(&args[3], default_stream);
	} else {
		ZVAL_NULL(&args[3]);
	}
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\register", args, 4, return_value) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		zval_ptr_dtor(&args[2]);
		zval_ptr_dtor(&args[3]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	zval_ptr_dtor(&args[2]);
	zval_ptr_dtor(&args[3]);
}

PHP_METHOD(AliasRegistry, unregister)
{
	zend_string *mount;
	zval args[1];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mount)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], mount);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\unregister", args, 1, return_value) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
}

PHP_METHOD(AliasRegistry, clear)
{
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\clear", NULL, 0, return_value) != SUCCESS) {
		RETURN_THROWS();
	}
}

PHP_METHOD(AliasRegistry, has)
{
	zend_string *mount;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mount)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], mount);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\has", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(AliasRegistry, list)
{
	zval ret;

	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\list", NULL, 0, &ret) != SUCCESS) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(AliasRegistry, resolve)
{
	zend_string *path;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], path);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\resolve", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(AliasRegistry, exportPath)
{
	zval *value;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(value)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&args[0], value);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\present", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

static const zend_function_entry raidkon_fs_alias_registry_methods[] = {
	PHP_ME(AliasRegistry, register, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(AliasRegistry, unregister, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(AliasRegistry, clear, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(AliasRegistry, has, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(AliasRegistry, list, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(AliasRegistry, resolve, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(AliasRegistry, exportPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

PHP_METHOD(FsRegistry, register)
{
	zend_string *prefix;
	zval *handler;
	zend_long priority = 0;
	zval args[3];

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(prefix)
		Z_PARAM_OBJECT(handler)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(priority)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], prefix);
	ZVAL_COPY(&args[1], handler);
	ZVAL_LONG(&args[2], priority);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\register", args, 3, return_value) != SUCCESS) {
		for (int i = 0; i < 3; i++) {
			zval_ptr_dtor(&args[i]);
		}
		RETURN_THROWS();
	}
	for (int i = 0; i < 3; i++) {
		zval_ptr_dtor(&args[i]);
	}
}

PHP_METHOD(FsRegistry, unregister)
{
	zval *handler;
	zval args[1];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(handler)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&args[0], handler);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\unregister", args, 1, return_value) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
}

PHP_METHOD(FsRegistry, unregisterByPrefix)
{
	zend_string *prefix;
	zval args[1];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(prefix)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], prefix);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\unregisterByPrefix", args, 1, return_value) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
}

PHP_METHOD(FsRegistry, clear)
{
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\clear", NULL, 0, return_value) != SUCCESS) {
		RETURN_THROWS();
	}
}

PHP_METHOD(FsRegistry, has)
{
	zend_string *prefix;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(prefix)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], prefix);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\has", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(FsRegistry, list)
{
	zval ret;

	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\list", NULL, 0, &ret) != SUCCESS) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(FsRegistry, get)
{
	zend_string *prefix;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(prefix)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&args[0], prefix);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\get", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(FsRegistry, resolve)
{
	zval *path;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&args[0], path);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\resolve", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(FsRegistry, native)
{
	zval ret;

	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\registry\\native", NULL, 0, &ret) != SUCCESS) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

static const zend_function_entry raidkon_fs_fs_registry_methods[] = {
	PHP_ME(FsRegistry, register, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, unregister, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, unregisterByPrefix, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, clear, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, has, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, list, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, get, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, resolve, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(FsRegistry, native, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_registries_minit(void)
{
	raidkon_fs_alias_registry_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\AliasRegistry", raidkon_fs_alias_registry_methods);
	zend_class_implements(raidkon_fs_alias_registry_ce, 1, raidkon_fs_alias_registry_interface_ce);

	raidkon_fs_fs_registry_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\FsRegistry", raidkon_fs_fs_registry_methods);
	zend_class_implements(raidkon_fs_fs_registry_ce, 1, raidkon_fs_fs_registry_interface_ce);
}

void raidkon_unified_spl_fs_registries_mshutdown(void)
{
}
