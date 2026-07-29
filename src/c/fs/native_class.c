/*
 * Internal C classes: raidkon\unified\fs\handler\native\Fs and EntityInfo.
 * Disk I/O via raidkon_unified_orig_call (pre-override Zend handlers).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/php_filestat.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_API.h"
#include "Zend/zend_enum.h"
#include "internal.h"
#include "api.h"
#include "native.h"

#include <string.h>

#define RAIDKON_FS_NATIVE_CLASS_FS "raidkon\\unified\\fs\\handler\\native\\Fs"
#define RAIDKON_FS_NATIVE_CLASS_ENTITYINFO "raidkon\\unified\\fs\\handler\\native\\EntityInfo"

zend_class_entry *raidkon_native_fs_ce = NULL;
static zend_class_entry *raidkon_native_pathinfo_ce = NULL;

typedef struct {
	zval path;
	zend_object std;
} raidkon_native_pathinfo_object;

static zend_object_handlers raidkon_native_pathinfo_handlers;

static inline raidkon_native_pathinfo_object *raidkon_native_pathinfo_from_obj(zend_object *obj)
{
	return (raidkon_native_pathinfo_object *)((char *)obj - XtOffsetOf(raidkon_native_pathinfo_object, std));
}

static zend_class_entry *raidkon_fs_native_lookup_class(const char *name)
{
	zend_string *zs;
	zend_class_entry *ce;

	zs = zend_string_init(name, strlen(name), 0);
	ce = zend_lookup_class(zs);
	zend_string_release(zs);

	return ce;
}

static void raidkon_fs_native_throw(const char *class_name, const char *message)
{
	zend_class_entry *ce = raidkon_fs_native_lookup_class(class_name);

	if (!ce) {
		ce = zend_ce_exception;
	}
	zend_throw_exception(ce, message, 0);
}

static bool raidkon_fs_native_orig_call_n(
	const char *func,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	return raidkon_unified_orig_call(func, args, num_args, return_value);
}

static bool raidkon_fs_native_orig_call1(const char *func, zval *arg0, zval *return_value)
{
	return raidkon_fs_native_orig_call_n(func, arg0, 1, return_value);
}

static bool raidkon_fs_native_orig_bool1(const char *func, zval *arg0)
{
	zval ret;

	if (!raidkon_fs_native_orig_call1(func, arg0, &ret)) {
		return 0;
	}
	bool result = zend_is_true(&ret);
	zval_ptr_dtor(&ret);

	return result;
}

static zend_result raidkon_fs_native_path_call_0(zval *path_obj, const char *method, zval *return_value)
{
	zend_call_method_with_0_params(Z_OBJ_P(path_obj), Z_OBJCE_P(path_obj), NULL, method, return_value);

	return SUCCESS;
}

static zend_result raidkon_fs_native_call_static_1(
	zend_class_entry *ce,
	const char *method,
	zval *arg0,
	zval *return_value
)
{
	zend_function *fn;

	if (!ce) {
		return FAILURE;
	}
	fn = zend_hash_str_find_ptr(&ce->function_table, method, strlen(method));
	if (!fn) {
		return FAILURE;
	}
	zend_call_known_function(fn, NULL, ce, return_value, 1, arg0, NULL);

	return Z_TYPE_P(return_value) == IS_OBJECT ? SUCCESS : FAILURE;
}

static zend_result raidkon_fs_native_path_to_stream(zval *path_obj, zval *stream_out)
{
	zval arg;

	ZVAL_TRUE(&arg);
	zend_call_method_with_1_params(Z_OBJ_P(path_obj), Z_OBJCE_P(path_obj), NULL, "getNormalize", stream_out, &arg);

	return Z_TYPE_P(stream_out) == IS_STRING ? SUCCESS : FAILURE;
}

static zend_result raidkon_fs_native_path_get_path_str(zval *path_obj, zval *path_out)
{
	return raidkon_fs_native_path_call_0(path_obj, "getPath", path_out);
}

static void raidkon_fs_native_read_obj_prop(zval *obj, const char *name, zval *out)
{
	ZVAL_UNDEF(out);
	zend_read_property(Z_OBJCE_P(obj), Z_OBJ_P(obj), name, strlen(name), 0, out);
}

static void raidkon_fs_native_apply_write_option_flags(zval *option_obj, zend_long *flags)
{
	zval mode_zv, lock_zv;

	if (!option_obj || Z_TYPE_P(option_obj) != IS_OBJECT) {
		return;
	}

	raidkon_fs_native_read_obj_prop(option_obj, "mode", &mode_zv);
	raidkon_fs_native_read_obj_prop(option_obj, "lock", &lock_zv);

	if (!Z_ISUNDEF(mode_zv) && Z_TYPE(mode_zv) == IS_OBJECT) {
		zend_object *mode_obj = Z_OBJ(mode_zv);

		if (mode_obj->ce->ce_flags & ZEND_ACC_ENUM) {
			zval *case_name_zv = zend_enum_fetch_case_name(mode_obj);

			if (Z_TYPE_P(case_name_zv) == IS_STRING
				&& zend_string_equals_literal(Z_STR_P(case_name_zv), "Append")) {
				*flags |= 8; /* FILE_APPEND */
			}
		}
	}
	if (!Z_ISUNDEF(lock_zv) && Z_TYPE(lock_zv) == IS_TRUE) {
		*flags |= 2; /* LOCK_EX */
	}
}

static zend_result raidkon_fs_native_path_of(zval *path_str, zval *out)
{
	zend_class_entry *path_ce;

	path_ce = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\Path");
	if (!path_ce) {
		return FAILURE;
	}

	if (raidkon_fs_native_call_static_1(path_ce, "of", path_str, out) != SUCCESS) {
		return FAILURE;
	}

	return Z_TYPE_P(out) == IS_OBJECT ? SUCCESS : FAILURE;
}

static zend_long raidkon_fs_native_stat_arr_long(zval *arr, const char *name, int idx)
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

static zend_result raidkon_fs_native_statinfo_from_array(zval *stat_arr, zval *out)
{
	zend_class_entry *ce;
	zend_function *ctor;
	zval argv[13];
	uint32_t i;

	ce = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\StatInfo");
	if (!ce) {
		return FAILURE;
	}

	ctor = zend_hash_str_find_ptr(&ce->function_table, ZEND_CONSTRUCTOR_FUNC_NAME, strlen(ZEND_CONSTRUCTOR_FUNC_NAME));
	if (!ctor) {
		return FAILURE;
	}

	ZVAL_LONG(&argv[0], raidkon_fs_native_stat_arr_long(stat_arr, "dev", 0));
	ZVAL_LONG(&argv[1], raidkon_fs_native_stat_arr_long(stat_arr, "ino", 1));
	ZVAL_LONG(&argv[2], raidkon_fs_native_stat_arr_long(stat_arr, "mode", 2));
	ZVAL_LONG(&argv[3], raidkon_fs_native_stat_arr_long(stat_arr, "nlink", 3));
	ZVAL_LONG(&argv[4], raidkon_fs_native_stat_arr_long(stat_arr, "uid", 4));
	ZVAL_LONG(&argv[5], raidkon_fs_native_stat_arr_long(stat_arr, "gid", 5));
	ZVAL_LONG(&argv[6], raidkon_fs_native_stat_arr_long(stat_arr, "rdev", 6));
	ZVAL_LONG(&argv[7], raidkon_fs_native_stat_arr_long(stat_arr, "size", 7));
	ZVAL_LONG(&argv[8], raidkon_fs_native_stat_arr_long(stat_arr, "atime", 8));
	ZVAL_LONG(&argv[9], raidkon_fs_native_stat_arr_long(stat_arr, "mtime", 9));
	ZVAL_LONG(&argv[10], raidkon_fs_native_stat_arr_long(stat_arr, "ctime", 10));
	ZVAL_LONG(&argv[11], raidkon_fs_native_stat_arr_long(stat_arr, "blksize", 11));
	ZVAL_LONG(&argv[12], raidkon_fs_native_stat_arr_long(stat_arr, "blocks", 12));

	object_init_ex(out, ce);
	zend_call_known_function(ctor, Z_OBJ_P(out), ce, NULL, 13, argv, NULL);

	for (i = 0; i < 13; i++) {
		zval_ptr_dtor(&argv[i]);
	}

	if (EG(exception)) {
		zval_ptr_dtor(out);
		ZVAL_NULL(out);

		return FAILURE;
	}

	return Z_TYPE_P(out) == IS_OBJECT ? SUCCESS : FAILURE;
}

static bool raidkon_fs_native_is_path_instance(zval *path_obj)
{
	zend_class_entry *path_ce = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\Path");

	if (!path_ce) {
		return 0;
	}

	return instanceof_function(Z_OBJCE_P(path_obj), path_ce);
}

static void raidkon_fs_native_pathinfo_free_obj(zend_object *obj)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(obj);

	zval_ptr_dtor(&pi->path);
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_fs_native_pathinfo_create_obj(zend_class_entry *ce)
{
	raidkon_native_pathinfo_object *pi;

	pi = ecalloc(1, sizeof(raidkon_native_pathinfo_object));
	zend_object_std_init(&pi->std, ce);
	object_properties_init(&pi->std, ce);
	ZVAL_UNDEF(&pi->path);
	pi->std.handlers = &raidkon_native_pathinfo_handlers;

	return &pi->std;
}

static zend_object *raidkon_fs_native_fs_create_obj(zend_class_entry *ce)
{
	zend_object *obj = zend_objects_new(ce);

	return obj;
}

/* --- EntityInfo --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_native_pathinfo_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_pathinfo_getPath, 0, 0, raidkon\\unified\\fs\\interfaces\\PathInterface, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_exists, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_isFile, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_isDir, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_isLink, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_isReadable, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_isWritable, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_isExecutable, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getSize, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_pathinfo_getType, 0, 0, raidkon\\unified\\fs\\interfaces\\PathType, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getMimeContentType, 0, 0, IS_STRING, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getModificationTime, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getAccessTime, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getMetadataChangeTime, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getPerms, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getOwner, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getGroup, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getInode, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_pathinfo_getStat, 0, 0, raidkon\\unified\\fs\\interfaces\\StatInfoInterface, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_pathinfo_getLstat, 0, 0, raidkon\\unified\\fs\\interfaces\\StatInfoInterface, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getLinkTarget, 0, 0, IS_STRING, 1)
ZEND_END_ARG_INFO()
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_pathinfo_getLinkInfo, 0, 0, IS_LONG, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_native_pathinfo, __construct)
{
	zend_string *path;
	raidkon_native_pathinfo_object *pi;
	zval path_zval, path_obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	ZVAL_STR(&path_zval, path);
	if (raidkon_fs_native_path_of(&path_zval, &path_obj) != SUCCESS) {
		RETURN_THROWS();
	}
	ZVAL_COPY_VALUE(&pi->path, &path_obj);
}

static zend_result raidkon_fs_native_pathinfo_get_stream(raidkon_native_pathinfo_object *pi, zval *stream_out)
{
	return raidkon_fs_native_path_to_stream(&pi->path, stream_out);
}

PHP_METHOD(raidkon_native_pathinfo, getPath)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));

	RETURN_OBJ_COPY(Z_OBJ(pi->path));
}

#define RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(method_name, php_func) \
PHP_METHOD(raidkon_native_pathinfo, method_name) \
{ \
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis())); \
	zval stream; \
	bool result; \
	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) { \
		RETURN_FALSE; \
	} \
	result = raidkon_fs_native_orig_bool1((php_func), &stream); \
	zval_ptr_dtor(&stream); \
	RETURN_BOOL(result); \
}

RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(exists, "file_exists")
RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(isFile, "is_file")
RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(isDir, "is_dir")
RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(isLink, "is_link")
RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(isReadable, "is_readable")
RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(isWritable, "is_writable")
RAIDKON_NATIVE_PATHINFO_BOOL_METHOD(isExecutable, "is_executable")

#undef RAIDKON_NATIVE_PATHINFO_BOOL_METHOD

PHP_METHOD(raidkon_native_pathinfo, getSize)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	zval stream, ret;

	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) {
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_bool1("is_file", &stream)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_call1("filesize", &stream, &ret)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	zval_ptr_dtor(&stream);
	if (Z_TYPE(ret) == IS_FALSE) {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&ret));
}

static zend_object *raidkon_fs_native_path_type_case(const char *case_name)
{
	zend_class_entry *path_type_ce = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\interfaces\\PathType");

	if (!path_type_ce) {
		return NULL;
	}

	return zend_enum_get_case_cstr(path_type_ce, case_name);
}

PHP_METHOD(raidkon_native_pathinfo, getType)
{
	zval statinfo, path_type;
	zend_object *case_obj;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) == SUCCESS
		&& Z_TYPE(statinfo) == IS_OBJECT) {
		zend_call_method_with_0_params(Z_OBJ(statinfo), Z_OBJCE(statinfo), NULL, "pathType", &path_type);
		zval_ptr_dtor(&statinfo);
		if (Z_TYPE(path_type) == IS_OBJECT) {
			zval case_name;
			zend_read_property(Z_OBJCE(path_type), Z_OBJ(path_type), "name", sizeof("name") - 1, 0, &case_name);
			if (Z_TYPE(case_name) == IS_STRING && strcmp(Z_STRVAL(case_name), "Unknown") != 0) {
				RETURN_OBJ_COPY(Z_OBJ(path_type));
			}
		}
		zval_ptr_dtor(&path_type);
	}

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "isLink", return_value) == SUCCESS
		&& zend_is_true(return_value)) {
		case_obj = raidkon_fs_native_path_type_case("Link");
		if (case_obj) {
			RETURN_OBJ_COPY(case_obj);
			return;
		}
		RETURN_NULL();
	}

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "isDir", return_value) == SUCCESS
		&& zend_is_true(return_value)) {
		case_obj = raidkon_fs_native_path_type_case("Dir");
		if (case_obj) {
			RETURN_OBJ_COPY(case_obj);
			return;
		}
		RETURN_NULL();
	}

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "isFile", return_value) == SUCCESS
		&& zend_is_true(return_value)) {
		case_obj = raidkon_fs_native_path_type_case("File");
		if (case_obj) {
			RETURN_OBJ_COPY(case_obj);
			return;
		}
		RETURN_NULL();
	}

	RETURN_NULL();
}

PHP_METHOD(raidkon_native_pathinfo, getMimeContentType)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	zval stream, ret;

	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) {
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_bool1("file_exists", &stream)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_call1("mime_content_type", &stream, &ret)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	zval_ptr_dtor(&stream);
	if (Z_TYPE(ret) != IS_STRING) {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
	ZVAL_COPY_VALUE(return_value, &ret);
}

PHP_METHOD(raidkon_native_pathinfo, getModificationTime)
{
	zval statinfo, mtime;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_read_property(Z_OBJCE(statinfo), Z_OBJ(statinfo), "mtime", sizeof("mtime") - 1, 0, &mtime);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(mtime) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&mtime));
}

PHP_METHOD(raidkon_native_pathinfo, getAccessTime)
{
	zval statinfo, atime;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_read_property(Z_OBJCE(statinfo), Z_OBJ(statinfo), "atime", sizeof("atime") - 1, 0, &atime);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(atime) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&atime));
}

PHP_METHOD(raidkon_native_pathinfo, getMetadataChangeTime)
{
	zval statinfo, ctime;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_read_property(Z_OBJCE(statinfo), Z_OBJ(statinfo), "ctime", sizeof("ctime") - 1, 0, &ctime);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(ctime) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&ctime));
}

PHP_METHOD(raidkon_native_pathinfo, getPerms)
{
	zval statinfo, perms;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_call_method_with_0_params(Z_OBJ(statinfo), Z_OBJCE(statinfo), NULL, "perms", &perms);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(perms) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&perms));
}

PHP_METHOD(raidkon_native_pathinfo, getOwner)
{
	zval statinfo, uid;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_read_property(Z_OBJCE(statinfo), Z_OBJ(statinfo), "uid", sizeof("uid") - 1, 0, &uid);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(uid) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&uid));
}

PHP_METHOD(raidkon_native_pathinfo, getGroup)
{
	zval statinfo, gid;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_read_property(Z_OBJCE(statinfo), Z_OBJ(statinfo), "gid", sizeof("gid") - 1, 0, &gid);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(gid) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&gid));
}

PHP_METHOD(raidkon_native_pathinfo, getInode)
{
	zval statinfo, ino;

	if (zend_call_method_with_0_params(Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getStat", &statinfo) != SUCCESS
		|| Z_TYPE(statinfo) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_read_property(Z_OBJCE(statinfo), Z_OBJ(statinfo), "ino", sizeof("ino") - 1, 0, &ino);
	zval_ptr_dtor(&statinfo);
	if (Z_TYPE(ino) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_LONG(zval_get_long(&ino));
}

PHP_METHOD(raidkon_native_pathinfo, getStat)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	zval stream, raw;

	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) {
		RETURN_NULL();
	}
	if (Z_TYPE(stream) != IS_STRING) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	php_stat(Z_STR(stream), FS_STAT, &raw);
	zval_ptr_dtor(&stream);
	if (Z_TYPE(raw) != IS_ARRAY) {
		zval_ptr_dtor(&raw);
		RETURN_NULL();
	}
	if (raidkon_fs_native_statinfo_from_array(&raw, return_value) != SUCCESS) {
		zval_ptr_dtor(&raw);
		RETURN_NULL();
	}
	zval_ptr_dtor(&raw);
}

PHP_METHOD(raidkon_native_pathinfo, getLstat)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	zval stream, raw;

	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) {
		RETURN_NULL();
	}
	if (Z_TYPE(stream) != IS_STRING) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	php_stat(Z_STR(stream), FS_LSTAT, &raw);
	zval_ptr_dtor(&stream);
	if (Z_TYPE(raw) != IS_ARRAY) {
		zval_ptr_dtor(&raw);
		RETURN_NULL();
	}
	if (raidkon_fs_native_statinfo_from_array(&raw, return_value) != SUCCESS) {
		zval_ptr_dtor(&raw);
		RETURN_NULL();
	}
	zval_ptr_dtor(&raw);
}

PHP_METHOD(raidkon_native_pathinfo, getLinkTarget)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	zval stream, ret;

	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) {
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_bool1("is_link", &stream)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_call1("readlink", &stream, &ret)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	zval_ptr_dtor(&stream);
	if (Z_TYPE(ret) != IS_STRING) {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
	ZVAL_COPY_VALUE(return_value, &ret);
}

PHP_METHOD(raidkon_native_pathinfo, getLinkInfo)
{
	raidkon_native_pathinfo_object *pi = raidkon_native_pathinfo_from_obj(Z_OBJ_P(getThis()));
	zval stream, ret;

	if (raidkon_fs_native_pathinfo_get_stream(pi, &stream) != SUCCESS) {
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_bool1("is_link", &stream)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	if (!raidkon_fs_native_orig_call1("linkinfo", &stream, &ret)) {
		zval_ptr_dtor(&stream);
		RETURN_NULL();
	}
	zval_ptr_dtor(&stream);
	if (Z_TYPE(ret) != IS_LONG) {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
	RETURN_LONG(Z_LVAL(ret));
}

static const zend_function_entry raidkon_native_pathinfo_methods[] = {
	ZEND_ME(raidkon_native_pathinfo, __construct, arginfo_raidkon_native_pathinfo_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getPath, arginfo_class_raidkon_native_pathinfo_getPath, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, exists, arginfo_class_raidkon_native_pathinfo_exists, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, isFile, arginfo_class_raidkon_native_pathinfo_isFile, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, isDir, arginfo_class_raidkon_native_pathinfo_isDir, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, isLink, arginfo_class_raidkon_native_pathinfo_isLink, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, isReadable, arginfo_class_raidkon_native_pathinfo_isReadable, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, isWritable, arginfo_class_raidkon_native_pathinfo_isWritable, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, isExecutable, arginfo_class_raidkon_native_pathinfo_isExecutable, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getSize, arginfo_class_raidkon_native_pathinfo_getSize, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getType, arginfo_class_raidkon_native_pathinfo_getType, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getMimeContentType, arginfo_class_raidkon_native_pathinfo_getMimeContentType, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getModificationTime, arginfo_class_raidkon_native_pathinfo_getModificationTime, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getAccessTime, arginfo_class_raidkon_native_pathinfo_getAccessTime, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getMetadataChangeTime, arginfo_class_raidkon_native_pathinfo_getMetadataChangeTime, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getPerms, arginfo_class_raidkon_native_pathinfo_getPerms, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getOwner, arginfo_class_raidkon_native_pathinfo_getOwner, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getGroup, arginfo_class_raidkon_native_pathinfo_getGroup, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getInode, arginfo_class_raidkon_native_pathinfo_getInode, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getStat, arginfo_class_raidkon_native_pathinfo_getStat, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getLstat, arginfo_class_raidkon_native_pathinfo_getLstat, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getLinkTarget, arginfo_class_raidkon_native_pathinfo_getLinkTarget, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_pathinfo, getLinkInfo, arginfo_class_raidkon_native_pathinfo_getLinkInfo, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- Fs --- */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_getRootDir, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_isOwn, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_fs_entities, 0, 1, raidkon\\unified\\fs\\interfaces\\PathIteratorInterface, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_clearCache, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_fs_getInfo, 0, 1, raidkon\\unified\\fs\\interfaces\\EntityInfoInterface, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_getContent, 0, 1, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\ReadOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_putContent, 0, 2, IS_LONG, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\WriteOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_class_raidkon_native_fs_open, 0, 2, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\OpenOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_hash, 0, 2, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, algorithm, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\HashOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_setChmod, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, permissions, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_setChown, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, user, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_setChgrp, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, group, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_touch, 0, 1, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, mtime, IS_LONG, 1, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, atime, IS_LONG, 1, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_unlink, 0, 1, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_mkdir, 0, 1, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\DirOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_rmdir, 0, 1, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_renameTo, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, destination, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_copyTo, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, destination, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_linkTo, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, link, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_symlinkTo, 0, 2, _IS_BOOL, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, target, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_realpath, 0, 1, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_isUpload, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_moveUpload, 0, 2, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, from, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, to, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_class_raidkon_native_fs_diskFreeSpace, 0, 1, MAY_BE_DOUBLE|MAY_BE_FALSE)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_class_raidkon_native_fs_diskTotalSpace, 0, 1, MAY_BE_DOUBLE|MAY_BE_FALSE)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_isBuffering, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_startBuffering, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_stopBuffering, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_class_raidkon_native_fs_initRegistryFiles, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, registry, raidkon\\unified\\fs\\interfaces\\RegistryFilesInterface, 0)
ZEND_END_ARG_INFO()

static void raidkon_fs_native_throw_path_op(zval *path_obj, const char *exc_class, const char *prefix)
{
	zval path_str;
	char msg[1024];
	size_t len;

	if (raidkon_fs_native_path_get_path_str(path_obj, &path_str) != SUCCESS || Z_TYPE(path_str) != IS_STRING) {
		raidkon_fs_native_throw(exc_class, prefix);
		return;
	}
	len = (size_t) snprintf(msg, sizeof(msg), "%s%s", prefix, Z_STRVAL(path_str));
	if (len >= sizeof(msg)) {
		len = sizeof(msg) - 1;
	}
	raidkon_fs_native_throw(exc_class, msg);
	zval_ptr_dtor(&path_str);
}

static void raidkon_fs_native_throw_path_str(const char *path, const char *exc_class, const char *prefix)
{
	char msg[1024];
	size_t len = (size_t) snprintf(msg, sizeof(msg), "%s%s", prefix, path ? path : "");
	if (len >= sizeof(msg)) {
		len = sizeof(msg) - 1;
	}
	raidkon_fs_native_throw(exc_class, msg);
}


PHP_METHOD(raidkon_native_fs, getRootDir)
{
	RETURN_STRING("/");
}

PHP_METHOD(raidkon_native_fs, isOwn)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	(void) path;
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, entities)
{
	zend_string *path;
	zval stream, children_arr, child_zv;
	zend_class_entry *iter_ce;
	raidkon_fs_path_t *fs_path = NULL;
	zend_array *children = NULL;
	zval *entry;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	if (!raidkon_fs_native_orig_bool1("is_dir", &stream)) {
		iter_ce = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\iterators\\ListIterator");
		if (!iter_ce) {
			RETURN_THROWS();
		}
		array_init(&children_arr);
		object_init_ex(return_value, iter_ce);
		zend_call_method_with_1_params(Z_OBJ_P(return_value), iter_ce, NULL, "__construct", NULL, &children_arr);
		zval_ptr_dtor(&children_arr);
		return;
	}

	fs_path = raidkon_fs_path_new(path);
	if (!fs_path) {
		RETURN_THROWS();
	}
	raidkon_fs_path_set_skip_dot_dirs(fs_path, false);
	children = raidkon_fs_path_list_children(fs_path);
	raidkon_fs_path_release(fs_path);

	array_init(&children_arr);
	if (children) {
		ZEND_HASH_FOREACH_VAL(children, entry) {
			if (Z_TYPE_P(entry) == IS_STRING) {
				ZVAL_STR_COPY(&child_zv, Z_STR_P(entry));
				zend_hash_next_index_insert(Z_ARR(children_arr), &child_zv);
			}
		} ZEND_HASH_FOREACH_END();
		zend_array_release(children);
	}

	iter_ce = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\iterators\\ListIterator");
	if (!iter_ce) {
		zval_ptr_dtor(&children_arr);
		RETURN_THROWS();
	}

	object_init_ex(return_value, iter_ce);
	zend_call_method_with_1_params(
		Z_OBJ_P(return_value),
		iter_ce,
		NULL,
		"__construct",
		NULL,
		&children_arr
	);
	zval_ptr_dtor(&children_arr);
}

PHP_METHOD(raidkon_native_fs, clearCache)
{
	zend_string *path = NULL;
	zval args[2];
	uint32_t num_args = 1;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(path)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_TRUE(&args[0]);
	if (path) {
		zval stream;
		ZVAL_STR(&stream, path);
		ZVAL_COPY(&args[1], &stream);
		num_args = 2;
	}
	raidkon_fs_native_orig_call_n("clearstatcache", args, num_args, return_value);
	if (num_args == 2) {
		zval_ptr_dtor(&args[1]);
	}
}

PHP_METHOD(raidkon_native_fs, getInfo)
{
	zend_string *path;
	zval path_zval;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_native_pathinfo_ce) {
		RETURN_THROWS();
	}
	object_init_ex(return_value, raidkon_native_pathinfo_ce);
	ZVAL_STR(&path_zval, path);
	zend_call_method_with_1_params(Z_OBJ_P(return_value), raidkon_native_pathinfo_ce, NULL, "__construct", NULL, &path_zval);
}

PHP_METHOD(raidkon_native_fs, getContent)
{
	zend_string *path;
	zval *option_obj = NULL;
	zval stream, args[5], content;
	uint32_t num_args = 3;
	zend_long offset = 0;
	zend_long length = 0;
	bool has_length = 0;
	bool use_include_path = 0;
	zval ctx_zv;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option_obj)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_NULL(&ctx_zv);

	if (option_obj) {
		zval zv;
		raidkon_fs_native_read_obj_prop(option_obj, "useIncludePath", &zv);
		use_include_path = zend_is_true(&zv);
		zval_ptr_dtor(&zv);
		raidkon_fs_native_read_obj_prop(option_obj, "context", &ctx_zv);
		raidkon_fs_native_read_obj_prop(option_obj, "offset", &zv);
		if (Z_TYPE(zv) == IS_LONG) {
			offset = Z_LVAL(zv);
		}
		zval_ptr_dtor(&zv);
		raidkon_fs_native_read_obj_prop(option_obj, "length", &zv);
		if (Z_TYPE(zv) != IS_NULL) {
			has_length = 1;
			length = zval_get_long(&zv);
		}
		zval_ptr_dtor(&zv);
	}

	ZVAL_COPY(&args[0], &stream);
	ZVAL_BOOL(&args[1], use_include_path);
	if (Z_TYPE(ctx_zv) == IS_RESOURCE) {
		ZVAL_COPY(&args[2], &ctx_zv);
	} else {
		ZVAL_NULL(&args[2]);
	}
	if (offset != 0 || has_length) {
		ZVAL_LONG(&args[3], offset);
		num_args = 4;
		if (has_length) {
			ZVAL_LONG(&args[4], length);
			num_args = 5;
		}
	}

	if (!raidkon_fs_native_orig_call_n("file_get_contents", args, num_args, &content)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&args[i]);
		}
		zval_ptr_dtor(&ctx_zv);
		RETURN_FALSE;
	}
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}
	zval_ptr_dtor(&ctx_zv);

	if (Z_TYPE(content) == IS_FALSE) {
		zval exists;
		if (!raidkon_fs_native_orig_call1("file_exists", &stream, &exists)) {
			raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\ReadException", "Cannot read: ");
		} else if (!zend_is_true(&exists)) {
			raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\NotFoundException", "Cannot read: ");
		} else {
			raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\ReadException", "Cannot read: ");
		}
		zval_ptr_dtor(&exists);
		RETURN_THROWS();
	}

	ZVAL_COPY_VALUE(return_value, &content);
}

PHP_METHOD(raidkon_native_fs, putContent)
{
	zend_string *path;
	zval *option_obj = NULL;
	zend_string *data;
	zval stream, args[4];
	zend_long flags = 0;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(path)
		Z_PARAM_STR(data)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option_obj)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);

	if (option_obj) {
		raidkon_fs_native_apply_write_option_flags(option_obj, &flags);
	}

	ZVAL_COPY(&args[0], &stream);
	ZVAL_STR(&args[1], data);
	ZVAL_LONG(&args[2], flags);
	if (option_obj) {
		zval ctx;
		raidkon_fs_native_read_obj_prop(option_obj, "context", &ctx);
		if (Z_TYPE(ctx) == IS_RESOURCE) {
			ZVAL_COPY(&args[3], &ctx);
		} else {
			ZVAL_NULL(&args[3]);
		}
		zval_ptr_dtor(&ctx);
	} else {
		ZVAL_NULL(&args[3]);
	}

	if (!raidkon_fs_native_orig_call_n("file_put_contents", args, 4, return_value)) {
		for (uint32_t i = 0; i < 4; i++) {
			zval_ptr_dtor(&args[i]);
		}
		RETURN_FALSE;
	}
	for (uint32_t i = 0; i < 4; i++) {
		zval_ptr_dtor(&args[i]);
	}

	if (Z_TYPE_P(return_value) == IS_FALSE) {
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\WriteException", "Cannot write: ");
		RETURN_THROWS();
	}
	RETVAL_LONG(zval_get_long(return_value));
}

PHP_METHOD(raidkon_native_fs, open)
{
	zend_string *path;
	zval *option_obj = NULL;
	zend_string *mode;
	zval stream, args[4];
	bool use_include_path = 0;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(path)
		Z_PARAM_STR(mode)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option_obj)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	if (option_obj) {
		zval zv;
		raidkon_fs_native_read_obj_prop(option_obj, "useIncludePath", &zv);
		use_include_path = zend_is_true(&zv);
		zval_ptr_dtor(&zv);
	}

	ZVAL_COPY(&args[0], &stream);
	ZVAL_STR(&args[1], mode);
	ZVAL_BOOL(&args[2], use_include_path);
	if (option_obj) {
		zval ctx;
		raidkon_fs_native_read_obj_prop(option_obj, "context", &ctx);
		if (Z_TYPE(ctx) == IS_RESOURCE) {
			ZVAL_COPY(&args[3], &ctx);
		} else {
			ZVAL_NULL(&args[3]);
		}
		zval_ptr_dtor(&ctx);
	} else {
		ZVAL_NULL(&args[3]);
	}

	if (!raidkon_fs_native_orig_call_n("fopen", args, 4, return_value)) {
		for (uint32_t i = 0; i < 4; i++) {
			zval_ptr_dtor(&args[i]);
		}
		RETURN_FALSE;
	}
	for (uint32_t i = 0; i < 4; i++) {
		zval_ptr_dtor(&args[i]);
	}

	if (Z_TYPE_P(return_value) == IS_FALSE) {
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OpenException", "Cannot open: ");
		RETURN_THROWS();
	}

	if (Z_TYPE_P(return_value) == IS_RESOURCE) {
		zval wrapped;
		zend_class_entry *native_ce = raidkon_fs_native_lookup_class("raidkon\\unified\\polyfill\\stream\\ResourceStream");

		if (raidkon_fs_native_call_static_1(native_ce, "of", return_value, &wrapped) == SUCCESS) {
			zval_ptr_dtor(return_value);
			ZVAL_COPY_VALUE(return_value, &wrapped);
		}
	}
}

PHP_METHOD(raidkon_native_fs, hash)
{
	zend_string *path;
	zval *option_obj = NULL;
	zend_string *algorithm;
	zval stream, args[3];
	uint32_t num_args = 2;
	bool binary = 0;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(path)
		Z_PARAM_STR(algorithm)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option_obj)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	if (option_obj) {
		zval zv;
		raidkon_fs_native_read_obj_prop(option_obj, "binary", &zv);
		binary = zend_is_true(&zv);
		zval_ptr_dtor(&zv);
	}

	ZVAL_STR(&args[0], algorithm);
	ZVAL_COPY(&args[1], &stream);
	if (binary) {
		ZVAL_TRUE(&args[2]);
		num_args = 3;
	}

	if (!raidkon_fs_native_orig_call_n("hash_file", args, num_args, return_value)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&args[i]);
		}
		RETURN_FALSE;
	}
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}

	if (Z_TYPE_P(return_value) != IS_STRING) {
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\ReadException", "Cannot hash: ");
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_native_fs, setChmod)
{
	zend_string *path;
	zend_long permissions;
	zval stream, args[2];

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(permissions)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_COPY(&args[0], &stream);
	ZVAL_LONG(&args[1], permissions);
	if (!raidkon_fs_native_orig_call_n("chmod", args, 2, return_value) || !zend_is_true(return_value)) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", "Cannot chmod: ");
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, setChown)
{
	zend_string *path;
	zval *user;
	zval stream, args[2];

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_ZVAL(user)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_COPY(&args[0], &stream);
	ZVAL_COPY(&args[1], user);
	if (!raidkon_fs_native_orig_call_n("chown", args, 2, return_value) || !zend_is_true(return_value)) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", "Cannot chown: ");
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, setChgrp)
{
	zend_string *path;
	zval *group;
	zval stream, args[2];

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_ZVAL(group)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_COPY(&args[0], &stream);
	ZVAL_COPY(&args[1], group);
	if (!raidkon_fs_native_orig_call_n("chgrp", args, 2, return_value) || !zend_is_true(return_value)) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", "Cannot chgrp: ");
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, touch)
{
	zend_string *path;
	zend_long mtime = 0, atime = 0;
	bool has_mtime = 0, has_atime = 0;
	zval stream, args[3];
	uint32_t num_args = 1;

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG_OR_NULL(mtime, has_mtime)
		Z_PARAM_LONG_OR_NULL(atime, has_atime)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_COPY(&args[0], &stream);
	if (has_mtime) {
		ZVAL_LONG(&args[1], mtime);
		num_args = 2;
		if (has_atime) {
			ZVAL_LONG(&args[2], atime);
			num_args = 3;
		}
	}
	if (!raidkon_fs_native_orig_call_n("touch", args, num_args, return_value) || !zend_is_true(return_value)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&args[i]);
		}
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", "Cannot touch: ");
		RETURN_THROWS();
	}
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}
	RETURN_TRUE;
}

static void raidkon_fs_native_fs_path_op_with_context(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *php_func,
	const char *exc_msg
)
{
	zend_string *path;
	zval *context = NULL;
	zval stream, args[2];
	uint32_t num_args = 1;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(context)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_COPY(&args[0], &stream);
	if (context) {
		ZVAL_COPY(&args[1], context);
		num_args = 2;
	}
	if (!raidkon_fs_native_orig_call_n(php_func, args, num_args, return_value) || !zend_is_true(return_value)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&args[i]);
		}
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", exc_msg);
		RETURN_THROWS();
	}
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, unlink)
{
	raidkon_fs_native_fs_path_op_with_context(INTERNAL_FUNCTION_PARAM_PASSTHRU, "unlink", "Cannot unlink: ");
}

PHP_METHOD(raidkon_native_fs, rmdir)
{
	raidkon_fs_native_fs_path_op_with_context(INTERNAL_FUNCTION_PARAM_PASSTHRU, "rmdir", "Cannot rmdir: ");
}

PHP_METHOD(raidkon_native_fs, mkdir)
{
	zend_string *path;
	zval *option_obj = NULL;
	zend_long permissions = 0777;
	bool recursive = 0;
	zval stream, args[4];
	uint32_t num_args = 3;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option_obj)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	if (option_obj) {
		zval zv;
		raidkon_fs_native_read_obj_prop(option_obj, "permissions", &zv);
		if (Z_TYPE(zv) == IS_LONG) {
			permissions = Z_LVAL(zv);
		}
		zval_ptr_dtor(&zv);
		raidkon_fs_native_read_obj_prop(option_obj, "recursive", &zv);
		recursive = zend_is_true(&zv);
		zval_ptr_dtor(&zv);
	}

	ZVAL_COPY(&args[0], &stream);
	ZVAL_LONG(&args[1], permissions);
	ZVAL_BOOL(&args[2], recursive);
	if (option_obj) {
		zval ctx;
		raidkon_fs_native_read_obj_prop(option_obj, "context", &ctx);
		if (Z_TYPE(ctx) == IS_RESOURCE) {
			ZVAL_COPY(&args[3], &ctx);
		} else {
			ZVAL_NULL(&args[3]);
		}
		zval_ptr_dtor(&ctx);
		num_args = 4;
	}

	if (!raidkon_fs_native_orig_call_n("mkdir", args, num_args, return_value) || !zend_is_true(return_value)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&args[i]);
		}
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", "Cannot mkdir: ");
		RETURN_THROWS();
	}
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}
	RETURN_TRUE;
}

static void raidkon_fs_native_fs_two_path_op(
	INTERNAL_FUNCTION_PARAMETERS,
	const char *php_func,
	const char *exc_msg
)
{
	zend_string *path, *dest;
	zval *context = NULL;
	zval stream, dest_stream, args[3];
	uint32_t num_args = 2;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(path)
		Z_PARAM_STR(dest)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(context)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_STR(&dest_stream, dest);
	ZVAL_COPY(&args[0], &stream);
	ZVAL_COPY(&args[1], &dest_stream);
	if (context) {
		ZVAL_COPY(&args[2], context);
		num_args = 3;
	}
	if (!raidkon_fs_native_orig_call_n(php_func, args, num_args, return_value) || !zend_is_true(return_value)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&args[i]);
		}
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\OperationException", exc_msg);
		RETURN_THROWS();
	}
	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&args[i]);
	}
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, renameTo)
{
	raidkon_fs_native_fs_two_path_op(INTERNAL_FUNCTION_PARAM_PASSTHRU, "rename", "Cannot rename: ");
}

PHP_METHOD(raidkon_native_fs, copyTo)
{
	raidkon_fs_native_fs_two_path_op(INTERNAL_FUNCTION_PARAM_PASSTHRU, "copy", "Cannot copy: ");
}

PHP_METHOD(raidkon_native_fs, linkTo)
{
	raidkon_fs_native_fs_two_path_op(INTERNAL_FUNCTION_PARAM_PASSTHRU, "link", "Cannot link: ");
}

PHP_METHOD(raidkon_native_fs, symlinkTo)
{
	zend_string *path;
	zend_string *target;
	zval stream, args[2];

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(target)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	ZVAL_STR_COPY(&args[0], target);
	ZVAL_COPY(&args[1], &stream);
	if (!raidkon_fs_native_orig_call_n("symlink", args, 2, return_value) || !zend_is_true(return_value)) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		zval_ptr_dtor(&stream);
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\SymlinkException", "Cannot symlink: ");
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	zval_ptr_dtor(&stream);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_native_fs, realpath)
{
	zend_string *path;
	zval stream, resolved;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);
	if (!raidkon_fs_native_orig_call1("realpath", &stream, &resolved)) {
		RETURN_FALSE;
	}
	if (Z_TYPE(resolved) != IS_STRING || Z_STRLEN(resolved) == 0) {
		zval_ptr_dtor(&resolved);
		raidkon_fs_native_throw_path_str(ZSTR_VAL(path), "raidkon\\unified\\exceptions\\fs\\NotFoundException", "Cannot resolve: ");
		RETURN_THROWS();
	}
	ZVAL_COPY_VALUE(return_value, &resolved);
}

static void raidkon_fs_native_return_double_or_false(zval *ret, zval *return_value)
{
	if (Z_TYPE_P(ret) == IS_DOUBLE) {
		ZVAL_DOUBLE(return_value, Z_DVAL_P(ret));
		return;
	}
	if (Z_TYPE_P(ret) == IS_LONG) {
		ZVAL_DOUBLE(return_value, (double) Z_LVAL_P(ret));
		return;
	}

	ZVAL_FALSE(return_value);
}

static void raidkon_fs_native_disk_space_method(INTERNAL_FUNCTION_PARAMETERS, const char *php_func)
{
	zend_string *path = NULL;
	zval stream, ret;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(path)
	ZEND_PARSE_PARAMETERS_END();

	if (path) {
		ZVAL_STR(&stream, path);
		if (!raidkon_fs_native_orig_call1(php_func, &stream, &ret)) {
			RETURN_FALSE;
		}
	} else if (!raidkon_fs_native_orig_call_n(php_func, NULL, 0, &ret)) {
		RETURN_FALSE;
	}

	raidkon_fs_native_return_double_or_false(&ret, return_value);
	zval_ptr_dtor(&ret);
}

PHP_METHOD(raidkon_native_fs, isUpload)
{
	zend_string *path;
	zval stream;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&stream, path);

	RETURN_BOOL(raidkon_fs_native_orig_bool1("is_uploaded_file", &stream));
}

PHP_METHOD(raidkon_native_fs, moveUpload)
{
	zend_string *from, *to;
	zval from_stream, to_stream, args[2];

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(from)
		Z_PARAM_STR(to)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&from_stream, from);
	ZVAL_STR(&to_stream, to);

	ZVAL_COPY(&args[0], &from_stream);
	ZVAL_COPY(&args[1], &to_stream);
	if (!raidkon_fs_native_orig_call_n("move_uploaded_file", args, 2, return_value)) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		RETURN_FALSE;
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_BOOL(zend_is_true(return_value));
}

PHP_METHOD(raidkon_native_fs, diskFreeSpace)
{
	raidkon_fs_native_disk_space_method(INTERNAL_FUNCTION_PARAM_PASSTHRU, "disk_free_space");
}

PHP_METHOD(raidkon_native_fs, diskTotalSpace)
{
	raidkon_fs_native_disk_space_method(INTERNAL_FUNCTION_PARAM_PASSTHRU, "disk_total_space");
}

PHP_METHOD(raidkon_native_fs, isBuffering)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_native_fs, startBuffering)
{
}

PHP_METHOD(raidkon_native_fs, stopBuffering)
{
}

PHP_METHOD(raidkon_native_fs, initRegistryFiles)
{
	zval *registry_zv;
	zend_class_entry *init_ce;
	zend_string *init_class;
	zend_string *apply_method;
	zval params[2];
	zval ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(registry_zv)
	ZEND_PARSE_PARAMETERS_END();

	init_class = zend_string_init("raidkon\\unified\\fs\\RegistryFilesInit", sizeof("raidkon\\unified\\fs\\RegistryFilesInit") - 1, 0);
	init_ce = zend_lookup_class(init_class);
	zend_string_release(init_class);
	if (!init_ce) {
		zend_throw_error(NULL, "raidkon\\unified\\fs\\RegistryFilesInit is not available");
		RETURN_THROWS();
	}

	ZVAL_OBJ_COPY(&params[0], Z_OBJ_P(ZEND_THIS));
	ZVAL_COPY(&params[1], registry_zv);

	apply_method = zend_string_init("apply", sizeof("apply") - 1, 0);
	zend_function *apply_fn = (zend_function *) zend_hash_find_ptr(&init_ce->function_table, apply_method);
	if (!apply_fn) {
		zend_string_release(apply_method);
		zval_ptr_dtor(&params[0]);
		zval_ptr_dtor(&params[1]);
		zend_throw_error(NULL, "raidkon\\unified\\fs\\RegistryFilesInit::apply is not available");
		RETURN_THROWS();
	}
	zend_call_known_function(apply_fn, NULL, init_ce, &ret, 2, params, NULL);
	zend_string_release(apply_method);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&params[0]);
	zval_ptr_dtor(&params[1]);
}

static const zend_function_entry raidkon_native_fs_methods[] = {
	ZEND_ME(raidkon_native_fs, getRootDir, arginfo_class_raidkon_native_fs_getRootDir, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, isOwn, arginfo_class_raidkon_native_fs_isOwn, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, entities, arginfo_class_raidkon_native_fs_entities, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, clearCache, arginfo_class_raidkon_native_fs_clearCache, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, getInfo, arginfo_class_raidkon_native_fs_getInfo, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, getContent, arginfo_class_raidkon_native_fs_getContent, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, putContent, arginfo_class_raidkon_native_fs_putContent, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, open, arginfo_class_raidkon_native_fs_open, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, hash, arginfo_class_raidkon_native_fs_hash, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, setChmod, arginfo_class_raidkon_native_fs_setChmod, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, setChown, arginfo_class_raidkon_native_fs_setChown, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, setChgrp, arginfo_class_raidkon_native_fs_setChgrp, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, touch, arginfo_class_raidkon_native_fs_touch, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, unlink, arginfo_class_raidkon_native_fs_unlink, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, mkdir, arginfo_class_raidkon_native_fs_mkdir, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, rmdir, arginfo_class_raidkon_native_fs_rmdir, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, renameTo, arginfo_class_raidkon_native_fs_renameTo, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, copyTo, arginfo_class_raidkon_native_fs_copyTo, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, linkTo, arginfo_class_raidkon_native_fs_linkTo, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, symlinkTo, arginfo_class_raidkon_native_fs_symlinkTo, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, realpath, arginfo_class_raidkon_native_fs_realpath, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, isUpload, arginfo_class_raidkon_native_fs_isUpload, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, moveUpload, arginfo_class_raidkon_native_fs_moveUpload, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, diskFreeSpace, arginfo_class_raidkon_native_fs_diskFreeSpace, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, diskTotalSpace, arginfo_class_raidkon_native_fs_diskTotalSpace, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, isBuffering, arginfo_class_raidkon_native_fs_isBuffering, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, startBuffering, arginfo_class_raidkon_native_fs_startBuffering, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, stopBuffering, arginfo_class_raidkon_native_fs_stopBuffering, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_native_fs, initRegistryFiles, arginfo_class_raidkon_native_fs_initRegistryFiles, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

static bool raidkon_fs_native_interfaces_attached = 0;

void raidkon_fs_native_register_class_entries(void)
{
	zend_class_entry ce_fs, ce_pi;

	if (raidkon_native_fs_ce) {
		return;
	}

	raidkon_native_pathinfo_handlers = *zend_get_std_object_handlers();
	raidkon_native_pathinfo_handlers.offset = XtOffsetOf(raidkon_native_pathinfo_object, std);
	raidkon_native_pathinfo_handlers.free_obj = raidkon_fs_native_pathinfo_free_obj;

	INIT_CLASS_ENTRY(ce_pi, RAIDKON_FS_NATIVE_CLASS_ENTITYINFO, raidkon_native_pathinfo_methods);
	raidkon_native_pathinfo_ce = zend_register_internal_class_with_flags(&ce_pi, NULL, ZEND_ACC_FINAL);
	raidkon_native_pathinfo_ce->create_object = raidkon_fs_native_pathinfo_create_obj;
	raidkon_native_pathinfo_ce->default_object_handlers = &raidkon_native_pathinfo_handlers;

	INIT_CLASS_ENTRY(ce_fs, RAIDKON_FS_NATIVE_CLASS_FS, raidkon_native_fs_methods);
	raidkon_native_fs_ce = zend_register_internal_class_with_flags(&ce_fs, NULL, ZEND_ACC_FINAL);
	raidkon_native_fs_ce->create_object = raidkon_fs_native_fs_create_obj;
}

void raidkon_fs_native_attach_interfaces(void)
{
	zend_class_entry *fs_iface, *pi_iface;

	if (raidkon_fs_native_interfaces_attached || !raidkon_native_fs_ce || !raidkon_native_pathinfo_ce) {
		return;
	}

	fs_iface = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\interfaces\\FsInterface");
	pi_iface = raidkon_fs_native_lookup_class("raidkon\\unified\\fs\\interfaces\\EntityInfoInterface");
	if (!fs_iface || !pi_iface) {
		return;
	}

	zend_class_implements(raidkon_native_fs_ce, 1, fs_iface);
	zend_class_implements(raidkon_native_pathinfo_ce, 1, pi_iface);
	raidkon_fs_native_interfaces_attached = 1;
}

void raidkon_fs_native_register_classes(void)
{
	raidkon_fs_native_register_class_entries();
	raidkon_fs_native_attach_interfaces();
}
