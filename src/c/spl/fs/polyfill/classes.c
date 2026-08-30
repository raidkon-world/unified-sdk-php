#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "polyfill_internal.h"
#include "polyfill.h"
#include "Zend/zend_interfaces.h"

zend_class_entry *raidkon_polyfill_fs_spl_file_info_ce;
zend_class_entry *raidkon_polyfill_fs_spl_file_object_ce;
zend_class_entry *raidkon_polyfill_fs_directory_iterator_ce;
zend_class_entry *raidkon_polyfill_fs_filesystem_iterator_ce;
zend_class_entry *raidkon_polyfill_fs_recursive_directory_iterator_ce;
zend_class_entry *raidkon_polyfill_fs_directory_ce;
zend_class_entry *raidkon_polyfill_fs_native_iterator_ce;

static zend_class_entry *raidkon_polyfill_fs_parent_spl_file_info_ce;
static zend_class_entry *raidkon_polyfill_fs_parent_spl_file_object_ce;
static zend_class_entry *raidkon_polyfill_fs_parent_directory_iterator_ce;
static zend_class_entry *raidkon_polyfill_fs_parent_filesystem_iterator_ce;
static zend_class_entry *raidkon_polyfill_fs_parent_recursive_directory_iterator_ce;
static zend_class_entry *raidkon_polyfill_fs_parent_directory_ce;

typedef struct {
	zend_string *path;
	zend_object std;
} raidkon_polyfill_spl_file_info_object;

typedef struct {
	zend_string *path;
	zval handle;
	zend_string *mode;
	zend_long object_flags;
	zend_long max_line_len;
	zend_string *csv_delimiter;
	zend_string *csv_enclosure;
	zend_string *csv_escape;
	zend_long iterator_key;
	zval iterator_line;
	zend_object std;
} raidkon_polyfill_spl_file_object_object;

typedef struct {
	zend_string *path;
	zval entries;
	zend_long position;
	zend_long flags;
	zend_object std;
} raidkon_polyfill_dir_iter_object;

typedef struct {
	zval entries;
	zend_long position;
	zend_object std;
} raidkon_polyfill_directory_object;

typedef struct {
	zend_long handle;
	zend_long index;
	zval path;
	zval option;
	zend_object std;
} raidkon_polyfill_native_iterator_object;

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_pf_fs_get_basename, 0, 0, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, suffix, IS_STRING, 1, "\"\"")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_pf_fs_has_children, 0, 0, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, allowLinks, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

static zend_object_handlers raidkon_polyfill_spl_file_info_handlers;
static zend_object_handlers raidkon_polyfill_spl_file_object_handlers;
static zend_object_handlers raidkon_polyfill_dir_iter_handlers;
static zend_object_handlers raidkon_polyfill_directory_handlers;
static zend_object_handlers raidkon_polyfill_native_iterator_handlers;

static inline raidkon_polyfill_spl_file_info_object *raidkon_polyfill_sfi_from_obj(zend_object *obj)
{
	return (raidkon_polyfill_spl_file_info_object *)((char *)obj - XtOffsetOf(raidkon_polyfill_spl_file_info_object, std));
}

static inline raidkon_polyfill_spl_file_object_object *raidkon_polyfill_sfo_from_obj(zend_object *obj)
{
	return (raidkon_polyfill_spl_file_object_object *)((char *)obj - XtOffsetOf(raidkon_polyfill_spl_file_object_object, std));
}

static inline raidkon_polyfill_dir_iter_object *raidkon_polyfill_di_from_obj(zend_object *obj)
{
	return (raidkon_polyfill_dir_iter_object *)((char *)obj - XtOffsetOf(raidkon_polyfill_dir_iter_object, std));
}

static inline raidkon_polyfill_directory_object *raidkon_polyfill_dir_from_obj(zend_object *obj)
{
	return (raidkon_polyfill_directory_object *)((char *)obj - XtOffsetOf(raidkon_polyfill_directory_object, std));
}

static inline raidkon_polyfill_native_iterator_object *raidkon_polyfill_ni_from_obj(zend_object *obj)
{
	return (raidkon_polyfill_native_iterator_object *)((char *)obj - XtOffsetOf(raidkon_polyfill_native_iterator_object, std));
}

static void raidkon_polyfill_dir_iter_init_entries(raidkon_polyfill_dir_iter_object *iter, zend_string *path, zend_long flags)
{
	zval filtered;
	zval *name_zv;
	zend_ulong idx;

	if (iter->path) {
		zend_string_release(iter->path);
	}
	iter->path = zend_string_copy(path);
	iter->position = 0;
	iter->flags = flags;

	if (!Z_ISUNDEF(iter->entries)) {
		zval_ptr_dtor(&iter->entries);
	}

	if (!raidkon_polyfill_fs_spl_dir_entries(path, &iter->entries)) {
		ZVAL_UNDEF(&iter->entries);
		return;
	}

	if ((flags & (1 << 4)) == 0) { /* FilesystemIterator::SKIP_DOTS */
		return;
	}

	array_init(&filtered);
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(iter->entries), name_zv) {
		if (Z_TYPE_P(name_zv) != IS_STRING) {
			continue;
		}
		if (zend_string_equals_literal(Z_STR_P(name_zv), ".")
			|| zend_string_equals_literal(Z_STR_P(name_zv), "..")) {
			continue;
		}
		Z_ADDREF_P(name_zv);
		add_next_index_zval(&filtered, name_zv);
	} ZEND_HASH_FOREACH_END();
	zval_ptr_dtor(&iter->entries);
	ZVAL_COPY_VALUE(&iter->entries, &filtered);
}

static zend_string *raidkon_polyfill_dir_iter_filename(raidkon_polyfill_dir_iter_object *iter)
{
	zval *name_zv;

	if (Z_ISUNDEF(iter->entries)) {
		return NULL;
	}
	name_zv = zend_hash_index_find(Z_ARRVAL(iter->entries), iter->position);
	if (!name_zv || Z_TYPE_P(name_zv) != IS_STRING) {
		return NULL;
	}

	return Z_STR_P(name_zv);
}

static zend_string *raidkon_polyfill_dir_iter_pathname(raidkon_polyfill_dir_iter_object *iter)
{
	zend_string *name = raidkon_polyfill_dir_iter_filename(iter);
	zend_string *combined;
	zval normalized;

	if (!name || !iter->path) {
		return NULL;
	}
	if (ZSTR_LEN(name) == 0) {
		return zend_string_init("", 0, 0);
	}

	combined = zend_strpprintf(0, "%s/%s", ZSTR_VAL(iter->path), ZSTR_VAL(name));
	if (!raidkon_polyfill_fs_spl_path(combined, &normalized)) {
		zend_string_release(combined);
		return NULL;
	}
	zend_string_release(combined);

	if (Z_TYPE(normalized) != IS_STRING) {
		zval_ptr_dtor(&normalized);
		return NULL;
	}

	return Z_STR(normalized);
}

static bool raidkon_polyfill_info_call_bool(zend_string *path, const char *method)
{
	zval info;
	zval result;

	if (!raidkon_polyfill_fs_path_info(path, &info)) {
		return 0;
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, method, &result);
	zval_ptr_dtor(&info);
	if (EG(exception)) {
		return 0;
	}
	bool value = Z_TYPE(result) == IS_TRUE;
	zval_ptr_dtor(&result);

	return value;
}

static zend_long raidkon_polyfill_info_call_long(zend_string *path, const char *method)
{
	zval info;
	zval result;
	zend_long value = 0;

	if (!raidkon_polyfill_fs_path_info(path, &info)) {
		return 0;
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, method, &result);
	zval_ptr_dtor(&info);
	if (EG(exception) || Z_TYPE(result) != IS_LONG) {
		zval_ptr_dtor(&result);
		return 0;
	}
	value = Z_LVAL(result);
	zval_ptr_dtor(&result);

	return value;
}

/* --- SplFileInfo --- */

static zend_object *raidkon_polyfill_spl_file_info_create(zend_class_entry *ce)
{
	raidkon_polyfill_spl_file_info_object *obj = zend_object_alloc(sizeof(raidkon_polyfill_spl_file_info_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	obj->path = NULL;
	obj->std.handlers = &raidkon_polyfill_spl_file_info_handlers;

	return &obj->std;
}

static void raidkon_polyfill_spl_file_info_free(zend_object *obj)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(obj);

	if (info->path) {
		zend_string_release(info->path);
		info->path = NULL;
	}
	zend_object_std_dtor(obj);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, __construct)
{
	zend_string *filename;
	zval normalized;
	zval parent_args[1];
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(filename)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_spl_path(filename, &normalized) || Z_TYPE(normalized) != IS_STRING) {
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}

	if (info->path) {
		zend_string_release(info->path);
	}
	info->path = zend_string_copy(Z_STR(normalized));

	if (raidkon_polyfill_fs_parent_spl_file_info_ce && raidkon_polyfill_fs_parent_spl_file_info_ce->constructor) {
		ZVAL_STR(&parent_args[0], info->path);
		zend_call_known_function(
			raidkon_polyfill_fs_parent_spl_file_info_ce->constructor,
			Z_OBJ_P(ZEND_THIS),
			raidkon_polyfill_fs_parent_spl_file_info_ce,
			NULL,
			1,
			parent_args,
			NULL
		);
		zval_ptr_dtor(&parent_args[0]);
		if (EG(exception)) {
			zval_ptr_dtor(&normalized);
			RETURN_THROWS();
		}
	}
	zval_ptr_dtor(&normalized);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, isDot)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_obj;
	zval info_zv;
	zval basename;

	if (!info->path || !raidkon_fs_path_ce) {
		RETURN_FALSE;
	}
	{
		zval path_arg;
		ZVAL_STR(&path_arg, info->path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&path_arg);
	}
	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "getInfo", &info_zv);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info_zv), Z_OBJCE(info_zv), NULL, "getBasename", &basename);
	zval_ptr_dtor(&info_zv);
	if (EG(exception) || Z_TYPE(basename) != IS_STRING) {
		zval_ptr_dtor(&basename);
		RETURN_FALSE;
	}
	{
		bool is_dot = zend_string_equals_literal(Z_STR(basename), ".")
			|| zend_string_equals_literal(Z_STR(basename), "..");
		zval_ptr_dtor(&basename);
		RETURN_BOOL(is_dot);
	}
}


static PHP_METHOD(raidkon_pf_SplFileInfo, getPathname)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!info->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(info->path);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, getPath)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_obj;
	zval info_zv;
	zval dirname;

	if (!info->path || !raidkon_fs_path_ce) {
		RETURN_EMPTY_STRING();
	}
	{
		zval path_arg;
		ZVAL_STR(&path_arg, info->path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			RETURN_EMPTY_STRING();
		}
		zval_ptr_dtor(&path_arg);
	}
	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "getInfo", &info_zv);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_1_params(Z_OBJ(info_zv), Z_OBJCE(info_zv), NULL, "getDirname", &dirname, NULL);
	zval_ptr_dtor(&info_zv);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	if (Z_TYPE(dirname) == IS_STRING) {
		RETURN_STR_COPY(Z_STR(dirname));
	}
	zval_ptr_dtor(&dirname);
	RETURN_EMPTY_STRING();
}

static PHP_METHOD(raidkon_pf_SplFileInfo, getFilename)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_obj;
	zval info_zv;

	if (!info->path || !raidkon_fs_path_ce) {
		RETURN_EMPTY_STRING();
	}
	{
		zval path_arg;
		ZVAL_STR(&path_arg, info->path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			RETURN_EMPTY_STRING();
		}
		zval_ptr_dtor(&path_arg);
	}
	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "getInfo", &info_zv);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info_zv), Z_OBJCE(info_zv), NULL, "getBasename", return_value);
	zval_ptr_dtor(&info_zv);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, isFile)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_BOOL(info->path && raidkon_polyfill_info_call_bool(info->path, "isFile"));
}

static PHP_METHOD(raidkon_pf_SplFileInfo, isDir)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_BOOL(info->path && raidkon_polyfill_info_call_bool(info->path, "isDir"));
}

static PHP_METHOD(raidkon_pf_SplFileInfo, isLink)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_BOOL(info->path && raidkon_polyfill_info_call_bool(info->path, "isLink"));
}

static PHP_METHOD(raidkon_pf_SplFileInfo, isReadable)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_BOOL(info->path && raidkon_polyfill_info_call_bool(info->path, "isReadable"));
}

static PHP_METHOD(raidkon_pf_SplFileInfo, isWritable)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_BOOL(info->path && raidkon_polyfill_info_call_bool(info->path, "isWritable"));
}

static PHP_METHOD(raidkon_pf_SplFileInfo, getSize)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_info;
	zval size;

	if (!info->path || !raidkon_polyfill_fs_path_info(info->path, &path_info)) {
		RETURN_FALSE;
	}
	zend_call_method_with_0_params(Z_OBJ(path_info), Z_OBJCE(path_info), NULL, "getSize", &size);
	zval_ptr_dtor(&path_info);
	if (EG(exception) || Z_TYPE(size) == IS_NULL) {
		zval_ptr_dtor(&size);
		RETURN_FALSE;
	}
	ZVAL_COPY(return_value, &size);
	zval_ptr_dtor(&size);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, getMTime)
{
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_LONG(info->path ? raidkon_polyfill_info_call_long(info->path, "getModificationTime") : 0);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, getFileInfo)
{
	zend_string *class_name = NULL;
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(class_name)
	ZEND_PARSE_PARAMETERS_END();

	(void) class_name;
	if (!info->path) {
		RETURN_NULL();
	}
	object_init_ex(return_value, raidkon_polyfill_fs_spl_file_info_ce);
	{
		zval arg;
		ZVAL_STR(&arg, info->path);
		zend_call_method_with_1_params(Z_OBJ_P(return_value), raidkon_polyfill_fs_spl_file_info_ce, NULL, "__construct", NULL, &arg);
		zval_ptr_dtor(&arg);
	}
}

static PHP_METHOD(raidkon_pf_SplFileInfo, getPathInfo)
{
	zend_string *class_name = NULL;
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_obj;
	zval info_zv;
	zval dirname;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(class_name)
	ZEND_PARSE_PARAMETERS_END();

	(void) class_name;
	if (!info->path || !raidkon_fs_path_ce) {
		RETURN_NULL();
	}
	{
		zval path_arg;
		ZVAL_STR(&path_arg, info->path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			RETURN_NULL();
		}
		zval_ptr_dtor(&path_arg);
	}
	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "getInfo", &info_zv);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	{
		zval one;
		ZVAL_LONG(&one, 1);
		zend_call_method_with_1_params(Z_OBJ(info_zv), Z_OBJCE(info_zv), NULL, "getDirname", &dirname, &one);
	}
	zval_ptr_dtor(&info_zv);
	if (EG(exception) || Z_TYPE(dirname) != IS_STRING) {
		zval_ptr_dtor(&dirname);
		RETURN_NULL();
	}
	object_init_ex(return_value, raidkon_polyfill_fs_spl_file_info_ce);
	{
		zval arg;
		ZVAL_COPY(&arg, &dirname);
		zend_call_method_with_1_params(Z_OBJ_P(return_value), raidkon_polyfill_fs_spl_file_info_ce, NULL, "__construct", NULL, &arg);
		zval_ptr_dtor(&arg);
	}
	zval_ptr_dtor(&dirname);
}

static PHP_METHOD(raidkon_pf_SplFileInfo, openFile)
{
	zend_string *mode = NULL;
	raidkon_polyfill_spl_file_info_object *info = raidkon_polyfill_sfi_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR(mode)
	ZEND_PARSE_PARAMETERS_END();

	if (!info->path) {
		RETURN_NULL();
	}
	object_init_ex(return_value, raidkon_polyfill_fs_spl_file_object_ce);
	{
		zval args[4];
		uint32_t argc = 1;
		ZVAL_STR(&args[0], info->path);
		if (mode) {
			ZVAL_STR(&args[1], mode);
			argc = 2;
		}
		zend_call_known_function(
			raidkon_polyfill_fs_spl_file_object_ce->constructor,
			Z_OBJ_P(return_value),
			raidkon_polyfill_fs_spl_file_object_ce,
			NULL,
			argc,
			args,
			NULL
		);
		for (uint32_t i = 0; i < argc; i++) {
			zval_ptr_dtor(&args[i]);
		}
	}
}

static const zend_function_entry raidkon_polyfill_spl_file_info_methods[] = {
	PHP_ME(raidkon_pf_SplFileInfo, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, isDot, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getPathname, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getFilename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, isFile, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, isDir, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, isLink, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, isReadable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, isWritable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getSize, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getMTime, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getFileInfo, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, getPathInfo, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileInfo, openFile, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- shared directory iterator --- */

static zend_object *raidkon_polyfill_dir_iter_create(zend_class_entry *ce)
{
	raidkon_polyfill_dir_iter_object *obj = zend_object_alloc(sizeof(raidkon_polyfill_dir_iter_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	obj->path = NULL;
	ZVAL_UNDEF(&obj->entries);
	obj->position = 0;
	obj->flags = 0;
	obj->std.handlers = &raidkon_polyfill_dir_iter_handlers;

	return &obj->std;
}

static void raidkon_polyfill_dir_iter_free(zend_object *obj)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(obj);

	if (iter->path) {
		zend_string_release(iter->path);
		iter->path = NULL;
	}
	if (!Z_ISUNDEF(iter->entries)) {
		zval_ptr_dtor(&iter->entries);
	}
	zend_object_std_dtor(obj);
}

static void raidkon_polyfill_dir_iter_ctor(INTERNAL_FUNCTION_PARAMETERS, zend_long default_flags)
{
	zend_string *path;
	zend_long flags = default_flags;
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zval normalized;
	zval parent_args[2];

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(flags)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_spl_path(path, &normalized) || Z_TYPE(normalized) != IS_STRING) {
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}

	if (!raidkon_polyfill_fs_entity_is_dir(Z_STR(normalized))) {
		raidkon_polyfill_fs_throw_unexpected_value("Cannot open directory: %s", ZSTR_VAL(path));
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}

	raidkon_polyfill_dir_iter_init_entries(iter, Z_STR(normalized), flags);

	if (raidkon_polyfill_fs_parent_directory_iterator_ce && raidkon_polyfill_fs_parent_directory_iterator_ce->constructor) {
		ZVAL_STRING(&parent_args[0], ".");
		ZVAL_LONG(&parent_args[1], flags);
		zend_call_known_function(
			raidkon_polyfill_fs_parent_directory_iterator_ce->constructor,
			Z_OBJ_P(ZEND_THIS),
			raidkon_polyfill_fs_parent_directory_iterator_ce,
			NULL,
			2,
			parent_args,
			NULL
		);
		zval_ptr_dtor(&parent_args[0]);
		zval_ptr_dtor(&parent_args[1]);
	}
	zval_ptr_dtor(&normalized);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, __construct)
{
	raidkon_polyfill_dir_iter_ctor(INTERNAL_FUNCTION_PARAM_PASSTHRU, 0);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, rewind)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	iter->position = 0;
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, next)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	iter->position++;
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, valid)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_BOOL(!Z_ISUNDEF(iter->entries) && zend_hash_index_exists(Z_ARRVAL(iter->entries), iter->position));
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, key)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_LONG(iter->position);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, isDot)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *name = raidkon_polyfill_dir_iter_filename(iter);

	if (!name) {
		RETURN_FALSE;
	}
	RETURN_BOOL(zend_string_equals_literal(name, ".") || zend_string_equals_literal(name, ".."));
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getFilename)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *name = raidkon_polyfill_dir_iter_filename(iter);

	if (!name) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(name);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getBasename)
{
	zend_string *suffix = NULL;
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *filename = raidkon_polyfill_dir_iter_filename(iter);
	size_t suffix_len;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR(suffix)
	ZEND_PARSE_PARAMETERS_END();

	if (!filename) {
		RETURN_EMPTY_STRING();
	}
	if (!suffix || ZSTR_LEN(suffix) == 0) {
		RETURN_STR_COPY(filename);
	}
	suffix_len = ZSTR_LEN(suffix);
	if (ZSTR_LEN(filename) >= suffix_len
		&& memcmp(ZSTR_VAL(filename) + ZSTR_LEN(filename) - suffix_len, ZSTR_VAL(suffix), suffix_len) == 0) {
		RETVAL_STRINGL(ZSTR_VAL(filename), ZSTR_LEN(filename) - suffix_len);
		return;
	}
	RETURN_STR_COPY(filename);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getPathname)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);

	if (!pathname) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR(pathname);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getPath)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!iter->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(iter->path);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, current)
{
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, isFile)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
	bool value;

	if (!pathname) {
		RETURN_FALSE;
	}
	value = raidkon_polyfill_info_call_bool(pathname, "isFile");
	zend_string_release(pathname);
	RETURN_BOOL(value);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, isDir)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
	bool value;

	if (!pathname) {
		RETURN_FALSE;
	}
	value = raidkon_polyfill_info_call_bool(pathname, "isDir");
	zend_string_release(pathname);
	RETURN_BOOL(value);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getSize)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
	zval path_info;
	zval size;

	if (!pathname) {
		RETURN_FALSE;
	}
	if (!raidkon_polyfill_fs_path_info(pathname, &path_info)) {
		zend_string_release(pathname);
		RETURN_FALSE;
	}
	zend_string_release(pathname);
	zend_call_method_with_0_params(Z_OBJ(path_info), Z_OBJCE(path_info), NULL, "getSize", &size);
	zval_ptr_dtor(&path_info);
	if (EG(exception) || Z_TYPE(size) == IS_NULL) {
		zval_ptr_dtor(&size);
		RETURN_FALSE;
	}
	ZVAL_COPY(return_value, &size);
	zval_ptr_dtor(&size);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getMTime)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
	zend_long value = 0;

	if (pathname) {
		value = raidkon_polyfill_info_call_long(pathname, "getModificationTime");
		zend_string_release(pathname);
	}
	RETURN_LONG(value);
}

static PHP_METHOD(raidkon_pf_DirectoryIterator, getPerms)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
	zend_long value = 0;

	if (pathname) {
		value = raidkon_polyfill_info_call_long(pathname, "getPerms");
		zend_string_release(pathname);
	}
	RETURN_LONG(value);
}

static const zend_function_entry raidkon_polyfill_directory_iterator_methods[] = {
	PHP_ME(raidkon_pf_DirectoryIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, rewind, arginfo_raidkon_spl_fs_iterator_rewind, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, next, arginfo_raidkon_spl_fs_iterator_next, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, valid, arginfo_raidkon_spl_fs_iterator_valid, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, key, arginfo_raidkon_spl_fs_iterator_key, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, isDot, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getFilename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getBasename, arginfo_raidkon_pf_fs_get_basename, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getPathname, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, current, arginfo_raidkon_spl_fs_iterator_current, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, isFile, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, isDir, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getSize, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getMTime, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_DirectoryIterator, getPerms, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- FilesystemIterator --- */

static PHP_METHOD(raidkon_pf_FilesystemIterator, __construct)
{
	raidkon_polyfill_dir_iter_ctor(INTERNAL_FUNCTION_PARAM_PASSTHRU, 0);
}

static PHP_METHOD(raidkon_pf_FilesystemIterator, getFlags)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	RETURN_LONG(iter->flags);
}

static PHP_METHOD(raidkon_pf_FilesystemIterator, key)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *name;
	zend_string *pathname;

	if ((iter->flags & (1 << 1)) != 0) { /* KEY_AS_FILENAME */
		name = raidkon_polyfill_dir_iter_filename(iter);
		if (!name) {
			RETURN_EMPTY_STRING();
		}
		RETURN_STR_COPY(name);
	}
	pathname = raidkon_polyfill_dir_iter_pathname(iter);
	if (!pathname) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR(pathname);
}

static PHP_METHOD(raidkon_pf_FilesystemIterator, current)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));

	if ((iter->flags & (1 << 0)) != 0) { /* CURRENT_AS_PATHNAME */
		zim_raidkon_pf_DirectoryIterator_getPathname(INTERNAL_FUNCTION_PARAM_PASSTHRU);
		return;
	}
	if ((iter->flags & (1 << 3)) != 0) { /* CURRENT_AS_SELF */
		RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
	}
	{
		zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
		if (!pathname) {
			RETURN_NULL();
		}
		object_init_ex(return_value, raidkon_polyfill_fs_spl_file_info_ce);
		{
			zval arg;
			ZVAL_STR(&arg, pathname);
			zend_call_method_with_1_params(
				Z_OBJ_P(return_value), raidkon_polyfill_fs_spl_file_info_ce, NULL, "__construct", NULL, &arg);
			zval_ptr_dtor(&arg);
		}
		zend_string_release(pathname);
	}
}

#define RAIDKON_POLYFILL_FI_FORWARD(method) \
static PHP_METHOD(raidkon_pf_FilesystemIterator, method) \
{ \
	zim_raidkon_pf_DirectoryIterator_##method(INTERNAL_FUNCTION_PARAM_PASSTHRU); \
}

RAIDKON_POLYFILL_FI_FORWARD(rewind)
RAIDKON_POLYFILL_FI_FORWARD(next)
RAIDKON_POLYFILL_FI_FORWARD(valid)
RAIDKON_POLYFILL_FI_FORWARD(isDot)
RAIDKON_POLYFILL_FI_FORWARD(getFilename)
RAIDKON_POLYFILL_FI_FORWARD(getBasename)
RAIDKON_POLYFILL_FI_FORWARD(getPathname)
RAIDKON_POLYFILL_FI_FORWARD(getPath)

static const zend_function_entry raidkon_polyfill_filesystem_iterator_methods[] = {
	PHP_ME(raidkon_pf_FilesystemIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, rewind, arginfo_raidkon_spl_fs_iterator_rewind, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, next, arginfo_raidkon_spl_fs_iterator_next, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, valid, arginfo_raidkon_spl_fs_iterator_valid, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, key, arginfo_raidkon_spl_fs_iterator_key, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, isDot, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, getFilename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, getBasename, arginfo_raidkon_pf_fs_get_basename, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, getPathname, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, getFlags, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_FilesystemIterator, current, arginfo_raidkon_spl_fs_iterator_current, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- RecursiveDirectoryIterator --- */

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, __construct)
{
	raidkon_polyfill_dir_iter_ctor(INTERNAL_FUNCTION_PARAM_PASSTHRU, 0);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, getChildren)
{
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname = raidkon_polyfill_dir_iter_pathname(iter);
	zval args[2];

	if (!pathname) {
		RETURN_THROWS();
	}
	object_init_ex(return_value, raidkon_polyfill_fs_recursive_directory_iterator_ce);
	ZVAL_STR(&args[0], pathname);
	ZVAL_LONG(&args[1], iter->flags);
	zend_call_known_function(
		raidkon_polyfill_fs_recursive_directory_iterator_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_polyfill_fs_recursive_directory_iterator_ce,
		NULL,
		2,
		args,
		NULL
	);
	zval_ptr_dtor(&args[0]);
	zend_string_release(pathname);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, hasChildren)
{
	bool allow_links = 0;
	raidkon_polyfill_dir_iter_object *iter = raidkon_polyfill_di_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *pathname;
	zval path_obj;
	zval entity;
	zval is_dir;
	zval valid;
	zval is_dot;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(allow_links)
	ZEND_PARSE_PARAMETERS_END();

	zend_call_method_with_0_params(Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "valid", &valid);
	if (Z_TYPE(valid) != IS_TRUE) {
		zval_ptr_dtor(&valid);
		RETURN_FALSE;
	}
	zval_ptr_dtor(&valid);

	zend_call_method_with_0_params(Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "isDot", &is_dot);
	if (Z_TYPE(is_dot) == IS_TRUE) {
		zval_ptr_dtor(&is_dot);
		RETURN_FALSE;
	}
	zval_ptr_dtor(&is_dot);

	pathname = raidkon_polyfill_dir_iter_pathname(iter);
	if (!pathname || !raidkon_fs_path_ce) {
		if (pathname) {
			zend_string_release(pathname);
		}
		RETURN_FALSE;
	}
	{
		zval path_arg;
		ZVAL_STR(&path_arg, pathname);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			zend_string_release(pathname);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&path_arg);
	}
	zend_string_release(pathname);
	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "entity", &entity);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(entity), Z_OBJCE(entity), NULL, "isDir", &is_dir);
	if (!EG(exception) && Z_TYPE(is_dir) == IS_TRUE) {
		zval_ptr_dtor(&is_dir);
		zval_ptr_dtor(&entity);
		RETURN_TRUE;
	}
	zval_ptr_dtor(&is_dir);
	(void) allow_links;
	zval_ptr_dtor(&entity);
	RETURN_FALSE;
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, key)
{
	zim_raidkon_pf_FilesystemIterator_key(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, getFlags)
{
	zim_raidkon_pf_FilesystemIterator_getFlags(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, current)
{
	zim_raidkon_pf_FilesystemIterator_current(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, rewind)
{
	zim_raidkon_pf_DirectoryIterator_rewind(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, next)
{
	zim_raidkon_pf_DirectoryIterator_next(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, valid)
{
	zim_raidkon_pf_DirectoryIterator_valid(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, isDot)
{
	zim_raidkon_pf_DirectoryIterator_isDot(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, getFilename)
{
	zim_raidkon_pf_DirectoryIterator_getFilename(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, getBasename)
{
	zim_raidkon_pf_DirectoryIterator_getBasename(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, getPathname)
{
	zim_raidkon_pf_DirectoryIterator_getPathname(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static PHP_METHOD(raidkon_pf_RecursiveDirectoryIterator, getPath)
{
	zim_raidkon_pf_DirectoryIterator_getPath(INTERNAL_FUNCTION_PARAM_PASSTHRU);
}

static const zend_function_entry raidkon_polyfill_recursive_directory_iterator_methods[] = {
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, rewind, arginfo_raidkon_spl_fs_iterator_rewind, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, next, arginfo_raidkon_spl_fs_iterator_next, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, valid, arginfo_raidkon_spl_fs_iterator_valid, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, key, arginfo_raidkon_spl_fs_iterator_key, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, isDot, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, getFilename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, getBasename, arginfo_raidkon_pf_fs_get_basename, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, getPathname, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, getFlags, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, current, arginfo_raidkon_spl_fs_iterator_current, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, getChildren, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_RecursiveDirectoryIterator, hasChildren, arginfo_raidkon_pf_fs_has_children, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- Directory --- */

static zend_object *raidkon_polyfill_directory_create(zend_class_entry *ce)
{
	raidkon_polyfill_directory_object *obj = zend_object_alloc(sizeof(raidkon_polyfill_directory_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	ZVAL_UNDEF(&obj->entries);
	obj->position = 0;
	obj->std.handlers = &raidkon_polyfill_directory_handlers;

	return &obj->std;
}

static void raidkon_polyfill_directory_free(zend_object *obj)
{
	raidkon_polyfill_directory_object *dir = raidkon_polyfill_dir_from_obj(obj);

	if (!Z_ISUNDEF(dir->entries)) {
		zval_ptr_dtor(&dir->entries);
	}
	zend_object_std_dtor(obj);
}

static PHP_METHOD(raidkon_pf_Directory, __construct)
{
	zend_string *path;
	zval normalized;
	raidkon_polyfill_directory_object *dir = raidkon_polyfill_dir_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_spl_path(path, &normalized) || Z_TYPE(normalized) != IS_STRING) {
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	if (!raidkon_polyfill_fs_entity_is_dir(Z_STR(normalized))) {
		raidkon_spl_fs_throw("raidkon\\unified\\exceptions\\RuntimeException", "Cannot open directory");
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	if (!Z_ISUNDEF(dir->entries)) {
		zval_ptr_dtor(&dir->entries);
	}
	if (!raidkon_polyfill_fs_spl_dir_entries(Z_STR(normalized), &dir->entries)) {
		if (EG(exception)) {
			zval_ptr_dtor(&normalized);
			RETURN_THROWS();
		}
		raidkon_spl_fs_throw("raidkon\\unified\\exceptions\\RuntimeException", "Cannot open directory");
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	dir->position = 0;
	zval_ptr_dtor(&normalized);
}

static PHP_METHOD(raidkon_pf_Directory, read)
{
	raidkon_polyfill_directory_object *dir = raidkon_polyfill_dir_from_obj(Z_OBJ_P(ZEND_THIS));
	zval *entry;

	if (Z_ISUNDEF(dir->entries)) {
		RETURN_FALSE;
	}
	entry = zend_hash_index_find(Z_ARRVAL(dir->entries), dir->position++);
	if (!entry || Z_TYPE_P(entry) != IS_STRING) {
		RETURN_FALSE;
	}
	RETURN_STR_COPY(Z_STR_P(entry));
}

static PHP_METHOD(raidkon_pf_Directory, rewind)
{
	raidkon_polyfill_directory_object *dir = raidkon_polyfill_dir_from_obj(Z_OBJ_P(ZEND_THIS));
	dir->position = 0;
}

static PHP_METHOD(raidkon_pf_Directory, close)
{
	raidkon_polyfill_directory_object *dir = raidkon_polyfill_dir_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!Z_ISUNDEF(dir->entries)) {
		zval_ptr_dtor(&dir->entries);
		ZVAL_UNDEF(&dir->entries);
	}
	dir->position = 0;
}

static const zend_function_entry raidkon_polyfill_directory_methods[] = {
	PHP_ME(raidkon_pf_Directory, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_Directory, read, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_Directory, rewind, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_Directory, close, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- SplFileObject (minimal IO) --- */

static zend_object *raidkon_polyfill_spl_file_object_create(zend_class_entry *ce)
{
	raidkon_polyfill_spl_file_object_object *obj = zend_object_alloc(sizeof(raidkon_polyfill_spl_file_object_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	obj->path = NULL;
	ZVAL_UNDEF(&obj->handle);
	obj->mode = NULL;
	obj->object_flags = 1; /* DROP_NEW_LINE */
	obj->max_line_len = 0;
	obj->csv_delimiter = zend_string_init(",", 1, 1);
	obj->csv_enclosure = zend_string_init("\"", 1, 1);
	obj->csv_escape = zend_string_init("\\", 1, 1);
	obj->iterator_key = 0;
	ZVAL_FALSE(&obj->iterator_line);
	obj->std.handlers = &raidkon_polyfill_spl_file_object_handlers;

	return &obj->std;
}

static void raidkon_polyfill_spl_file_object_free(zend_object *obj)
{
	raidkon_polyfill_spl_file_object_object *file = raidkon_polyfill_sfo_from_obj(obj);

	if (file->path) {
		zend_string_release(file->path);
	}
	if (!Z_ISUNDEF(file->handle)) {
		if (Z_TYPE(file->handle) == IS_RESOURCE) {
			zval args[1];
			zval ret;
			ZVAL_COPY(&args[0], &file->handle);
			raidkon_spl_fs_call_ns_func("fclose", args, 1, &ret);
			zval_ptr_dtor(&args[0]);
			zval_ptr_dtor(&ret);
		}
		zval_ptr_dtor(&file->handle);
	}
	if (file->mode) {
		zend_string_release(file->mode);
	}
	if (file->csv_delimiter) {
		zend_string_release(file->csv_delimiter);
	}
	if (file->csv_enclosure) {
		zend_string_release(file->csv_enclosure);
	}
	if (file->csv_escape) {
		zend_string_release(file->csv_escape);
	}
	if (!Z_ISUNDEF(file->iterator_line)) {
		zval_ptr_dtor(&file->iterator_line);
	}
	zend_object_std_dtor(obj);
}

static PHP_METHOD(raidkon_pf_SplFileObject, __construct)
{
	zend_string *filename, *mode = NULL;
	bool use_include_path = 0;
	zval *context = NULL;
	raidkon_polyfill_spl_file_object_object *file = raidkon_polyfill_sfo_from_obj(Z_OBJ_P(ZEND_THIS));
	zval normalized;
	zval path_obj;
	zval entity;
	zval open_option;
	zval handle;
	zval parent_args[1];

	ZEND_PARSE_PARAMETERS_START(1, 4)
		Z_PARAM_STR(filename)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR(mode)
		Z_PARAM_BOOL(use_include_path)
		Z_PARAM_ZVAL(context)
	ZEND_PARSE_PARAMETERS_END();

	(void) use_include_path;
	(void) context;

	if (!raidkon_polyfill_fs_spl_path(filename, &normalized) || Z_TYPE(normalized) != IS_STRING) {
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	if (file->path) {
		zend_string_release(file->path);
	}
	file->path = zend_string_copy(Z_STR(normalized));
	if (file->mode) {
		zend_string_release(file->mode);
	}
	file->mode = zend_string_copy(mode ? mode : ZSTR_INIT_LITERAL("r", 0));

	if (!raidkon_fs_path_ce || !raidkon_fs_open_option_ce) {
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	{
		zval path_arg;
		ZVAL_STR(&path_arg, file->path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			zval_ptr_dtor(&normalized);
			RETURN_THROWS();
		}
		zval_ptr_dtor(&path_arg);
	}
	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "entity", &entity);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	object_init_ex(&open_option, raidkon_fs_open_option_ce);
	{
		zval args[2];
		ZVAL_BOOL(&args[0], use_include_path);
		ZVAL_NULL(&args[1]);
		zend_call_method_with_2_params(
			Z_OBJ(open_option), raidkon_fs_open_option_ce, NULL, "__construct", NULL, &args[0], &args[1]);
		zval_ptr_dtor(&args[0]);
	}
	{
		zval mode_zv;
		ZVAL_STR(&mode_zv, file->mode);
		zend_call_method_with_2_params(
			Z_OBJ(entity), Z_OBJCE(entity), NULL, "open", &handle, &mode_zv, &open_option);
		zval_ptr_dtor(&mode_zv);
	}
	zval_ptr_dtor(&entity);
	zval_ptr_dtor(&open_option);
	if (EG(exception) || Z_TYPE(handle) == IS_NULL) {
		zval_ptr_dtor(&handle);
		raidkon_spl_fs_throw("raidkon\\unified\\exceptions\\RuntimeException", "Cannot open file");
		zval_ptr_dtor(&normalized);
		RETURN_THROWS();
	}
	{
		zval to_resource_args[1];
		ZVAL_COPY(&to_resource_args[0], &handle);
		if (raidkon_spl_fs_call_ns_func(
			"raidkon\\unified\\polyfill\\stream\\toResource",
			to_resource_args,
			1,
			&file->handle
		) != SUCCESS) {
			zval_ptr_dtor(&to_resource_args[0]);
			zval_ptr_dtor(&handle);
			zval_ptr_dtor(&normalized);
			RETURN_THROWS();
		}
		zval_ptr_dtor(&to_resource_args[0]);
	}
	zval_ptr_dtor(&handle);

	if (raidkon_polyfill_fs_parent_spl_file_object_ce && raidkon_polyfill_fs_parent_spl_file_object_ce->constructor) {
		ZVAL_STRING(&parent_args[0], "php://memory");
		zend_call_known_function(
			raidkon_polyfill_fs_parent_spl_file_object_ce->constructor,
			Z_OBJ_P(ZEND_THIS),
			raidkon_polyfill_fs_parent_spl_file_object_ce,
			NULL,
			1,
			parent_args,
			NULL
		);
		zval_ptr_dtor(&parent_args[0]);
	}
	zval_ptr_dtor(&normalized);
}

static PHP_METHOD(raidkon_pf_SplFileObject, getPathname)
{
	raidkon_polyfill_spl_file_object_object *file = raidkon_polyfill_sfo_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!file->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(file->path);
}

static PHP_METHOD(raidkon_pf_SplFileObject, eof)
{
	raidkon_polyfill_spl_file_object_object *file = raidkon_polyfill_sfo_from_obj(Z_OBJ_P(ZEND_THIS));
	zval args[1];
	zval result;

	if (Z_ISUNDEF(file->handle)) {
		RETURN_TRUE;
	}
	ZVAL_COPY(&args[0], &file->handle);
	if (raidkon_spl_fs_call_ns_func("feof", args, 1, &result) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_BOOL(Z_TYPE(result) == IS_TRUE);
}

static const zend_function_entry raidkon_polyfill_spl_file_object_methods[] = {
	PHP_ME(raidkon_pf_SplFileObject, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileObject, getPathname, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(raidkon_pf_SplFileObject, eof, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- NativeIterator --- */

static zend_object *raidkon_polyfill_native_iterator_create(zend_class_entry *ce)
{
	raidkon_polyfill_native_iterator_object *obj = zend_object_alloc(sizeof(raidkon_polyfill_native_iterator_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	obj->handle = 0;
	obj->index = 0;
	ZVAL_UNDEF(&obj->path);
	ZVAL_UNDEF(&obj->option);
	obj->std.handlers = &raidkon_polyfill_native_iterator_handlers;

	return &obj->std;
}

static void raidkon_polyfill_native_iterator_free(zend_object *obj)
{
	raidkon_polyfill_native_iterator_object *iter = raidkon_polyfill_ni_from_obj(obj);

	if (iter->handle > 0) {
		zval args[1];
		zval ret;
		ZVAL_LONG(&args[0], iter->handle);
		raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\native\\iterator\\release", args, 1, &ret);
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&ret);
		iter->handle = 0;
	}
	if (!Z_ISUNDEF(iter->path)) {
		zval_ptr_dtor(&iter->path);
	}
	if (!Z_ISUNDEF(iter->option)) {
		zval_ptr_dtor(&iter->option);
	}
	zend_object_std_dtor(obj);
}

static PHP_METHOD(raidkon_pf_NativeIterator, __construct)
{
	zval *path;
	zval *option = NULL;
	raidkon_polyfill_native_iterator_object *iter = raidkon_polyfill_ni_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_ce)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS(option, raidkon_fs_iterator_option_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&iter->path, path);
	if (option) {
		ZVAL_COPY(&iter->option, option);
	} else if (raidkon_fs_iterator_option_ce) {
		object_init_ex(&iter->option, raidkon_fs_iterator_option_ce);
	} else {
		ZVAL_NULL(&iter->option);
	}
	RETURN_NULL();
}

static const zend_function_entry raidkon_polyfill_native_iterator_methods[] = {
	PHP_ME(raidkon_pf_NativeIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_polyfill_classes_minit(void)
{
	zend_class_entry ce;

	raidkon_polyfill_fs_parent_spl_file_info_ce = NULL;
	raidkon_polyfill_fs_parent_spl_file_object_ce = NULL;
	raidkon_polyfill_fs_parent_directory_iterator_ce = NULL;
	raidkon_polyfill_fs_parent_filesystem_iterator_ce = NULL;
	raidkon_polyfill_fs_parent_recursive_directory_iterator_ce = NULL;
	raidkon_polyfill_fs_parent_directory_ce = NULL;

	raidkon_polyfill_spl_file_info_handlers = *zend_get_std_object_handlers();
	raidkon_polyfill_spl_file_info_handlers.offset = XtOffsetOf(raidkon_polyfill_spl_file_info_object, std);
	raidkon_polyfill_spl_file_info_handlers.free_obj = raidkon_polyfill_spl_file_info_free;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "SplFileInfo", raidkon_polyfill_spl_file_info_methods);
	raidkon_polyfill_fs_spl_file_info_ce = zend_register_internal_class_ex(
		&ce,
		raidkon_polyfill_fs_parent_spl_file_info_ce ? raidkon_polyfill_fs_parent_spl_file_info_ce : NULL
	);
	raidkon_polyfill_fs_spl_file_info_ce->create_object = raidkon_polyfill_spl_file_info_create;
	raidkon_polyfill_fs_spl_file_info_ce->default_object_handlers = &raidkon_polyfill_spl_file_info_handlers;

	raidkon_polyfill_dir_iter_handlers = *zend_get_std_object_handlers();
	raidkon_polyfill_dir_iter_handlers.offset = XtOffsetOf(raidkon_polyfill_dir_iter_object, std);
	raidkon_polyfill_dir_iter_handlers.free_obj = raidkon_polyfill_dir_iter_free;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "DirectoryIterator", raidkon_polyfill_directory_iterator_methods);
	raidkon_polyfill_fs_directory_iterator_ce = zend_register_internal_class_ex(
		&ce,
		raidkon_polyfill_fs_spl_file_info_ce
	);
	raidkon_polyfill_fs_directory_iterator_ce->create_object = raidkon_polyfill_dir_iter_create;
	raidkon_polyfill_fs_directory_iterator_ce->default_object_handlers = &raidkon_polyfill_dir_iter_handlers;
	if (zend_ce_iterator) {
		zend_class_implements(raidkon_polyfill_fs_directory_iterator_ce, 1, zend_ce_iterator);
	}

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "FilesystemIterator", raidkon_polyfill_filesystem_iterator_methods);
	raidkon_polyfill_fs_filesystem_iterator_ce = zend_register_internal_class_ex(
		&ce,
		raidkon_polyfill_fs_directory_iterator_ce
	);
	raidkon_polyfill_fs_filesystem_iterator_ce->create_object = raidkon_polyfill_dir_iter_create;
	raidkon_polyfill_fs_filesystem_iterator_ce->default_object_handlers = &raidkon_polyfill_dir_iter_handlers;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "RecursiveDirectoryIterator", raidkon_polyfill_recursive_directory_iterator_methods);
	raidkon_polyfill_fs_recursive_directory_iterator_ce = zend_register_internal_class_ex(
		&ce,
		raidkon_polyfill_fs_filesystem_iterator_ce
	);
	raidkon_polyfill_fs_recursive_directory_iterator_ce->create_object = raidkon_polyfill_dir_iter_create;
	raidkon_polyfill_fs_recursive_directory_iterator_ce->default_object_handlers = &raidkon_polyfill_dir_iter_handlers;
	if (zend_ce_iterator) {
		zend_class_implements(raidkon_polyfill_fs_recursive_directory_iterator_ce, 1, zend_ce_iterator);
	}

	raidkon_polyfill_directory_handlers = *zend_get_std_object_handlers();
	raidkon_polyfill_directory_handlers.offset = XtOffsetOf(raidkon_polyfill_directory_object, std);
	raidkon_polyfill_directory_handlers.free_obj = raidkon_polyfill_directory_free;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "Directory", raidkon_polyfill_directory_methods);
	raidkon_polyfill_fs_directory_ce = zend_register_internal_class_ex(
		&ce,
		raidkon_polyfill_fs_parent_directory_ce ? raidkon_polyfill_fs_parent_directory_ce : NULL
	);
	raidkon_polyfill_fs_directory_ce->create_object = raidkon_polyfill_directory_create;
	raidkon_polyfill_fs_directory_ce->default_object_handlers = &raidkon_polyfill_directory_handlers;

	raidkon_polyfill_spl_file_object_handlers = *zend_get_std_object_handlers();
	raidkon_polyfill_spl_file_object_handlers.offset = XtOffsetOf(raidkon_polyfill_spl_file_object_object, std);
	raidkon_polyfill_spl_file_object_handlers.free_obj = raidkon_polyfill_spl_file_object_free;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "SplFileObject", raidkon_polyfill_spl_file_object_methods);
	raidkon_polyfill_fs_spl_file_object_ce = zend_register_internal_class_ex(
		&ce,
		raidkon_polyfill_fs_spl_file_info_ce
	);
	raidkon_polyfill_fs_spl_file_object_ce->create_object = raidkon_polyfill_spl_file_object_create;
	raidkon_polyfill_fs_spl_file_object_ce->default_object_handlers = &raidkon_polyfill_spl_file_object_handlers;
	if (zend_ce_iterator) {
		zend_class_implements(raidkon_polyfill_fs_spl_file_object_ce, 1, zend_ce_iterator);
	}

	raidkon_polyfill_native_iterator_handlers = *zend_get_std_object_handlers();
	raidkon_polyfill_native_iterator_handlers.offset = XtOffsetOf(raidkon_polyfill_native_iterator_object, std);
	raidkon_polyfill_native_iterator_handlers.free_obj = raidkon_polyfill_native_iterator_free;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_POLYFILL_FS_NS, "NativeIterator", raidkon_polyfill_native_iterator_methods);
	raidkon_polyfill_fs_native_iterator_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_polyfill_fs_native_iterator_ce->create_object = raidkon_polyfill_native_iterator_create;
	raidkon_polyfill_fs_native_iterator_ce->default_object_handlers = &raidkon_polyfill_native_iterator_handlers;
	if (raidkon_fs_path_iterator_interface_ce) {
		zend_class_implements(raidkon_polyfill_fs_native_iterator_ce, 1, raidkon_fs_path_iterator_interface_ce);
	}
	if (zend_ce_iterator) {
		zend_class_implements(raidkon_polyfill_fs_native_iterator_ce, 1, zend_ce_iterator);
	}
}

void raidkon_unified_spl_fs_polyfill_classes_mshutdown(void)
{
}
