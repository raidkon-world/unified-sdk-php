#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_entity_ce;
zend_class_entry *raidkon_fs_entity_info_ce;
zend_class_entry *raidkon_fs_finder_ce;

typedef struct {
	zval path;
	zend_object std;
} raidkon_fs_entity_info_object;

typedef struct {
	zval path;
	zval fs;
	zend_object std;
} raidkon_fs_entity_object;

static zend_object_handlers raidkon_fs_entity_handlers;

static inline raidkon_fs_entity_object *raidkon_fs_entity_from_obj(zend_object *obj)
{
	return (raidkon_fs_entity_object *)((char *)obj - XtOffsetOf(raidkon_fs_entity_object, std));
}

static zend_object *raidkon_fs_entity_create_obj(zend_class_entry *ce)
{
	raidkon_fs_entity_object *obj = zend_object_alloc(sizeof(raidkon_fs_entity_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	ZVAL_UNDEF(&obj->path);
	ZVAL_UNDEF(&obj->fs);
	obj->std.handlers = &raidkon_fs_entity_handlers;

	return &obj->std;
}

static void raidkon_fs_entity_free_obj(zend_object *obj)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(obj);

	if (!Z_ISUNDEF(entity->path)) {
		zval_ptr_dtor(&entity->path);
	}
	if (!Z_ISUNDEF(entity->fs)) {
		zval_ptr_dtor(&entity->fs);
	}
	zend_object_std_dtor(obj);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_entity_ctor, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, path, raidkon\\unified\\fs\\interfaces\\PathInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Entity, __construct)
{
	zval *path;
	zval args[1];
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!Z_ISUNDEF(entity->path)) {
		zval_ptr_dtor(&entity->path);
	}
	ZVAL_COPY(&entity->path, path);

	ZVAL_COPY(&args[0], path);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_fs_registry_ce, "resolve", args, 1, &entity->fs) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
}

PHP_METHOD(Entity, __toString)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_ISUNDEF(entity->path)) {
		RETURN_EMPTY_STRING();
	}
	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getPath", return_value);
}

PHP_METHOD(Entity, getPath)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_ISUNDEF(entity->path)) {
		RETURN_NULL();
	}
	RETURN_OBJ_COPY(Z_OBJ(entity->path));
}

PHP_METHOD(Entity, getInfo)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_str;

	if (Z_ISUNDEF(entity->fs) || Z_ISUNDEF(entity->path)) {
		RETURN_NULL();
	}
	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getPath", &path_str);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_1_params(
		Z_OBJ(entity->fs), Z_OBJCE(entity->fs), NULL, "getInfo", return_value, &path_str);
	zval_ptr_dtor(&path_str);
}

PHP_METHOD(Entity, exists)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "exists", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isFile)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isFile", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isDir)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isDir", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isLink)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isLink", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isReadable)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isReadable", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isWritable)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isWritable", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isExecutable)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isExecutable", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, basename)
{
	zend_string *suffix = NULL;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_info, basename_zv;
	zend_string *basename;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(suffix)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_ISUNDEF(entity->path)) {
		RETURN_EMPTY_STRING();
	}

	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getInfo", &path_info);
	if (EG(exception) || Z_TYPE(path_info) != IS_OBJECT) {
		zval_ptr_dtor(&path_info);
		RETURN_EMPTY_STRING();
	}

	zend_call_method_with_0_params(
		Z_OBJ(path_info), Z_OBJCE(path_info), NULL, "getBasename", &basename_zv);
	zval_ptr_dtor(&path_info);
	if (EG(exception) || Z_TYPE(basename_zv) != IS_STRING) {
		zval_ptr_dtor(&basename_zv);
		RETURN_EMPTY_STRING();
	}

	basename = Z_STR(basename_zv);
	if (suffix && ZSTR_LEN(suffix) > 0 && ZSTR_LEN(basename) >= ZSTR_LEN(suffix)
		&& memcmp(ZSTR_VAL(basename) + ZSTR_LEN(basename) - ZSTR_LEN(suffix), ZSTR_VAL(suffix), ZSTR_LEN(suffix)) == 0) {
		RETVAL_STRINGL(ZSTR_VAL(basename), ZSTR_LEN(basename) - ZSTR_LEN(suffix));
		zval_ptr_dtor(&basename_zv);
		return;
	}

	RETURN_COPY_VALUE(&basename_zv);
}

static const zend_function_entry raidkon_fs_entity_methods[] = {
	PHP_ME(Entity, __construct, arginfo_raidkon_fs_entity_ctor, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, __toString, arginfo_raidkon_spl_fs_to_string, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getInfo, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, exists, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isFile, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isDir, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isLink, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isReadable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isWritable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isExecutable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, basename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(EntityInfo, __construct)
{
	zval *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	(void) path;
}

static const zend_function_entry raidkon_fs_entity_info_methods[] = {
	PHP_ME(EntityInfo, __construct, arginfo_raidkon_fs_entity_ctor, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(Finder, create)
{
	object_init_ex(return_value, raidkon_fs_finder_ce);
}

static const zend_function_entry raidkon_fs_finder_methods[] = {
	PHP_ME(Finder, create, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_entity_minit(void)
{
	zend_class_entry ce;

	raidkon_fs_entity_handlers = *zend_get_std_object_handlers();
	raidkon_fs_entity_handlers.offset = XtOffsetOf(raidkon_fs_entity_object, std);
	raidkon_fs_entity_handlers.free_obj = raidkon_fs_entity_free_obj;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_FS_NS, "Entity", raidkon_fs_entity_methods);
	raidkon_fs_entity_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_fs_entity_ce->create_object = raidkon_fs_entity_create_obj;
	raidkon_fs_entity_ce->default_object_handlers = &raidkon_fs_entity_handlers;
	zend_class_implements(raidkon_fs_entity_ce, 1, raidkon_fs_entity_interface_ce);

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_FS_NS, "EntityInfo", raidkon_fs_entity_info_methods);
	raidkon_fs_entity_info_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_class_implements(raidkon_fs_entity_info_ce, 1, raidkon_fs_entity_info_interface_ce);

	raidkon_fs_finder_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\Finder", raidkon_fs_finder_methods);
	zend_class_implements(raidkon_fs_finder_ce, 1, raidkon_fs_finder_interface_ce);
}

void raidkon_unified_spl_fs_entity_mshutdown(void)
{
}
