#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"
#include "../../fs/api.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_path_ce;
zend_class_entry *raidkon_fs_path_info_ce;

typedef struct {
	zend_string *path;
	zend_object std;
} raidkon_fs_path_object;

typedef struct {
	zval path;
	zend_object std;
} raidkon_fs_path_info_object;

static zend_object_handlers raidkon_fs_path_handlers;
static zend_object_handlers raidkon_fs_path_info_handlers;

static inline raidkon_fs_path_object *raidkon_fs_path_from_obj(zend_object *obj)
{
	return (raidkon_fs_path_object *)((char *)obj - XtOffsetOf(raidkon_fs_path_object, std));
}

static inline raidkon_fs_path_info_object *raidkon_fs_path_info_from_obj(zend_object *obj)
{
	return (raidkon_fs_path_info_object *)((char *)obj - XtOffsetOf(raidkon_fs_path_info_object, std));
}

static zend_object *raidkon_fs_path_create_obj(zend_class_entry *ce)
{
	raidkon_fs_path_object *obj = zend_object_alloc(sizeof(raidkon_fs_path_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	obj->path = NULL;
	obj->std.handlers = &raidkon_fs_path_handlers;

	return &obj->std;
}

static void raidkon_fs_path_free_obj(zend_object *obj)
{
	raidkon_fs_path_object *path_obj = raidkon_fs_path_from_obj(obj);

	if (path_obj->path) {
		zend_string_release(path_obj->path);
		path_obj->path = NULL;
	}
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_fs_path_clone_obj(zend_object *obj)
{
	raidkon_fs_path_object *src = raidkon_fs_path_from_obj(obj);
	raidkon_fs_path_object *dst;
	zend_object *new_obj = raidkon_fs_path_create_obj(obj->ce);

	dst = raidkon_fs_path_from_obj(new_obj);
	if (src->path) {
		dst->path = zend_string_copy(src->path);
	}

	return new_obj;
}

static zend_object *raidkon_fs_path_info_create_obj(zend_class_entry *ce)
{
	raidkon_fs_path_info_object *obj = zend_object_alloc(sizeof(raidkon_fs_path_info_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	ZVAL_UNDEF(&obj->path);
	obj->std.handlers = &raidkon_fs_path_info_handlers;

	return &obj->std;
}

static void raidkon_fs_path_info_free_obj(zend_object *obj)
{
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(obj);

	if (!Z_ISUNDEF(info->path)) {
		zval_ptr_dtor(&info->path);
	}
	zend_object_std_dtor(obj);
}

static void raidkon_fs_path_init_from_string(zend_object *obj, zend_string *path)
{
	raidkon_fs_path_object *path_obj = raidkon_fs_path_from_obj(obj);

	if (path_obj->path) {
		zend_string_release(path_obj->path);
	}
	path_obj->path = zend_string_copy(path);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_path_absolute, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_path_normalize, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_fs_path_of, 0, 1, raidkon\\unified\\fs\\Path, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_path_set_path, 0, 1, IS_OBJECT, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_path_get_normalize, 0, 0, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, absolute, _IS_BOOL, 1, "false")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_fs_path_dirname, 0, 0, raidkon\\unified\\fs\\interfaces\\PathInterface, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, levels, IS_LONG, 0, "1")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_path_put_content, 0, 1, IS_LONG, 1)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\WriteOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_path_info_ctor, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, path, raidkon\\unified\\fs\\interfaces\\PathInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Path, absolute)
{
	zend_string *path;
	zval path_obj;
	zval normalized;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&path_obj, raidkon_fs_path_ce);
	raidkon_fs_path_init_from_string(Z_OBJ(path_obj), path);
	{
		zval abs_true;
		ZVAL_TRUE(&abs_true);
		zend_call_method_with_1_params(
			Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "getNormalize", &normalized, &abs_true);
	}
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&normalized);
}

PHP_METHOD(Path, normalize)
{
	zend_string *path;
	zval path_obj;
	zval normalized;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&path_obj, raidkon_fs_path_ce);
	raidkon_fs_path_init_from_string(Z_OBJ(path_obj), path);
	zend_call_method_with_0_params(
		Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "getNormalize", &normalized);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&normalized);
}

PHP_METHOD(Path, of)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(return_value, raidkon_fs_path_ce);
	raidkon_fs_path_init_from_string(Z_OBJ_P(return_value), path);
}

PHP_METHOD(Path, __toString)
{
	raidkon_fs_path_object *obj = raidkon_fs_path_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!obj->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(obj->path);
}

PHP_METHOD(Path, getPath)
{
	raidkon_fs_path_object *obj = raidkon_fs_path_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!obj->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(obj->path);
}

PHP_METHOD(Path, setPath)
{
	zend_string *path;
	zend_object *clone_obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	clone_obj = raidkon_fs_path_clone_obj(Z_OBJ_P(ZEND_THIS));
	raidkon_fs_path_init_from_string(clone_obj, path);
	RETURN_OBJ(clone_obj);
}

PHP_METHOD(Path, toNormalize)
{
	zval normalized;
	zend_object *clone_obj;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getNormalize", &normalized);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	clone_obj = raidkon_fs_path_clone_obj(Z_OBJ_P(ZEND_THIS));
	raidkon_fs_path_init_from_string(clone_obj, Z_STR(normalized));
	zval_ptr_dtor(&normalized);
	RETURN_OBJ(clone_obj);
}

PHP_METHOD(Path, getNormalize)
{
	raidkon_fs_path_object *obj = raidkon_fs_path_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_bool absolute = 0;
	zval args[1];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(absolute)
	ZEND_PARSE_PARAMETERS_END();

	if (!obj->path) {
		RETURN_EMPTY_STRING();
	}

	ZVAL_STR(&args[0], obj->path);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\path\\normalize", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);

	if (absolute) {
		zend_string *abs = raidkon_fs_resolve_mount_path(Z_STR(ret));
		zend_string *resolved = raidkon_fs_resolve(abs);
		zval_ptr_dtor(&ret);
		zend_string_release(abs);
		RETURN_STR(resolved);
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(Path, getInfo)
{
	object_init_ex(return_value, raidkon_fs_path_info_ce);
	zend_call_method_with_1_params(
		Z_OBJ_P(return_value), raidkon_fs_path_info_ce, NULL, "__construct", NULL, ZEND_THIS);
}

PHP_METHOD(Path, dirname)
{
	zend_long levels = 1;
	raidkon_fs_path_object *obj = raidkon_fs_path_from_obj(Z_OBJ_P(ZEND_THIS));
	zval args[2];
	zval dirname_zv;
	zval resolved_zv;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(levels)
	ZEND_PARSE_PARAMETERS_END();

	if (!obj->path) {
		object_init_ex(return_value, raidkon_fs_path_ce);
		return;
	}

	ZVAL_STR(&args[0], obj->path);
	ZVAL_LONG(&args[1], levels);
	if (raidkon_spl_fs_call_ns_func("dirname", args, 2, &dirname_zv) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);

	ZVAL_COPY(&args[0], &dirname_zv);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_alias_registry_ce, "resolve", args, 1, &resolved_zv) != SUCCESS) {
		zval_ptr_dtor(&dirname_zv);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&dirname_zv);
	object_init_ex(return_value, raidkon_fs_path_ce);
	raidkon_fs_path_init_from_string(Z_OBJ_P(return_value), Z_STR(resolved_zv));
	zval_ptr_dtor(&resolved_zv);
}

PHP_METHOD(Path, entity)
{
	object_init_ex(return_value, raidkon_fs_entity_ce);
	zend_call_method_with_1_params(
		Z_OBJ_P(return_value), raidkon_fs_entity_ce, NULL, "__construct", NULL, ZEND_THIS);
}

PHP_METHOD(Path, entities)
{
	zval iter;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "iterator", &iter);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(iter), Z_OBJCE(iter), NULL, "toArray", return_value);
	zval_ptr_dtor(&iter);
}

PHP_METHOD(Path, iterator)
{
	zval *option = NULL;
	zval iter_opt;
	zval filter_zv;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(option, raidkon_fs_entities_option_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!option) {
		object_init_ex(&iter_opt, raidkon_fs_entities_option_ce);
		option = &iter_opt;
	}

	object_init_ex(return_value, raidkon_fs_entities_iterator_ce);
	zend_call_method_with_2_params(
		Z_OBJ_P(return_value), raidkon_fs_entities_iterator_ce, NULL, "__construct", NULL, option, ZEND_THIS);

	if (option == &iter_opt) {
		zval_ptr_dtor(&iter_opt);
	}
	if (EG(exception)) {
		return;
	}

	zend_call_method_with_0_params(Z_OBJ_P(option), Z_OBJCE_P(option), NULL, "getFilter", &filter_zv);
	if (EG(exception) || Z_TYPE(filter_zv) != IS_OBJECT) {
		return;
	}

	{
		zval filtered;
		object_init_ex(&filtered, raidkon_fs_filtered_iterator_ce);
		zend_call_method_with_2_params(
			Z_OBJ(filtered), raidkon_fs_filtered_iterator_ce, NULL, "__construct", NULL, return_value, &filter_zv);
		zval_ptr_dtor(&filter_zv);
		if (!EG(exception)) {
			zval_ptr_dtor(return_value);
			ZVAL_COPY_VALUE(return_value, &filtered);
		} else {
			zval_ptr_dtor(&filtered);
		}
	}
}

PHP_METHOD(Path, getContent)
{
	zval *option = NULL;
	zval entity;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(option, raidkon_fs_read_option_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "entity", &entity);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_1_params(
		Z_OBJ(entity), Z_OBJCE(entity), NULL, "getContent", return_value, option);
	zval_ptr_dtor(&entity);
}

PHP_METHOD(Path, putContent)
{
	zend_string *data;
	zval *option = NULL;
	zval entity;
	zval data_zv;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(data)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(option, raidkon_fs_write_option_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "entity", &entity);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	ZVAL_STR(&data_zv, data);
	zend_call_method_with_2_params(
		Z_OBJ(entity), Z_OBJCE(entity), NULL, "putContent", return_value, &data_zv, option);
	zval_ptr_dtor(&data_zv);
	zval_ptr_dtor(&entity);
}

static const zend_function_entry raidkon_fs_path_methods[] = {
	PHP_ME(Path, absolute, arginfo_raidkon_fs_path_absolute, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Path, normalize, arginfo_raidkon_fs_path_normalize, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Path, of, arginfo_raidkon_fs_path_of, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Path, __toString, arginfo_raidkon_spl_fs_to_string, ZEND_ACC_PUBLIC)
	PHP_ME(Path, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, setPath, arginfo_raidkon_fs_path_set_path, ZEND_ACC_PUBLIC)
	PHP_ME(Path, toNormalize, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, getNormalize, arginfo_raidkon_fs_path_get_normalize, ZEND_ACC_PUBLIC)
	PHP_ME(Path, getInfo, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, dirname, arginfo_raidkon_fs_path_dirname, ZEND_ACC_PUBLIC)
	PHP_ME(Path, entity, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, entities, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, iterator, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, getContent, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Path, putContent, arginfo_raidkon_fs_path_put_content, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(PathInfo, __construct)
{
	zval *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));
	if (!Z_ISUNDEF(info->path)) {
		zval_ptr_dtor(&info->path);
	}
	ZVAL_COPY(&info->path, path);
}

PHP_METHOD(PathInfo, getPath)
{
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_ISUNDEF(info->path)) {
		RETURN_NULL();
	}
	RETURN_OBJ_COPY(Z_OBJ(info->path));
}

static const zend_function_entry raidkon_fs_path_info_methods[] = {
	PHP_ME(PathInfo, __construct, arginfo_raidkon_fs_path_info_ctor, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_path_minit(void)
{
	zend_class_entry ce;

	raidkon_fs_path_handlers = *zend_get_std_object_handlers();
	raidkon_fs_path_handlers.offset = XtOffsetOf(raidkon_fs_path_object, std);
	raidkon_fs_path_handlers.free_obj = raidkon_fs_path_free_obj;
	raidkon_fs_path_handlers.clone_obj = raidkon_fs_path_clone_obj;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_FS_NS, "Path", raidkon_fs_path_methods);
	raidkon_fs_path_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_fs_path_ce->create_object = raidkon_fs_path_create_obj;
	raidkon_fs_path_ce->default_object_handlers = &raidkon_fs_path_handlers;
	zend_class_implements(raidkon_fs_path_ce, 1, raidkon_fs_path_interface_ce);

	raidkon_fs_path_info_handlers = *zend_get_std_object_handlers();
	raidkon_fs_path_info_handlers.offset = XtOffsetOf(raidkon_fs_path_info_object, std);
	raidkon_fs_path_info_handlers.free_obj = raidkon_fs_path_info_free_obj;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_FS_NS, "PathInfo", raidkon_fs_path_info_methods);
	raidkon_fs_path_info_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_fs_path_info_ce->create_object = raidkon_fs_path_info_create_obj;
	raidkon_fs_path_info_ce->default_object_handlers = &raidkon_fs_path_info_handlers;
	zend_class_implements(raidkon_fs_path_info_ce, 1, raidkon_fs_path_info_interface_ce);
}

void raidkon_unified_spl_fs_path_mshutdown(void)
{
}
