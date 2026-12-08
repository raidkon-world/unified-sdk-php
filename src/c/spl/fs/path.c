#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"
#include "../../bootstrap.h"
#include "../../bootstrap_internal.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_path_ce;
zend_class_entry *raidkon_fs_path_info_ce;

typedef struct {
	zend_string *path;
	zend_object std;
} raidkon_fs_path_object;

typedef struct {
	zval path;
	zend_string *basename;
	zend_string *extension;
	zend_string *filename;
	zend_string *scheme;
	zend_string *host;
	zend_string *user;
	zend_string *password;
	zend_long port;
	zend_bool has_port;
	zend_bool absolute;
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
		dst->path = zend_string_init(ZSTR_VAL(src->path), ZSTR_LEN(src->path), 0);
	}

	return new_obj;
}

static void raidkon_fs_path_info_release_optional(zend_string **value)
{
	if (*value) {
		zend_string_release(*value);
		*value = NULL;
	}
}

static void raidkon_fs_path_info_release_cached(raidkon_fs_path_info_object *info)
{
	raidkon_fs_path_info_release_optional(&info->basename);
	raidkon_fs_path_info_release_optional(&info->extension);
	raidkon_fs_path_info_release_optional(&info->filename);
	raidkon_fs_path_info_release_optional(&info->scheme);
	raidkon_fs_path_info_release_optional(&info->host);
	raidkon_fs_path_info_release_optional(&info->user);
	raidkon_fs_path_info_release_optional(&info->password);
	info->has_port = 0;
	info->absolute = 0;
}

static zend_string *raidkon_fs_path_info_optional_copy(zend_string *value)
{
	if (!value || ZSTR_LEN(value) == 0) {
		return NULL;
	}

	return zend_string_copy(value);
}

static zend_bool raidkon_fs_path_info_string_is_absolute(zend_string *path)
{
	const char *p = ZSTR_VAL(path);
	size_t len = ZSTR_LEN(path);
	const char *scheme_end;
	const char *s;

	if (len == 0) {
		return 0;
	}
	if (p[0] == '/') {
		return 1;
	}
	scheme_end = strstr(p, "://");
	if (!scheme_end || scheme_end == p) {
		return 0;
	}
	for (s = p; s < scheme_end; s++) {
		if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')
			|| (*s >= '0' && *s <= '9') || *s == '+' || *s == '-' || *s == '.')) {
			return 0;
		}
	}

	return 1;
}

static zend_string *raidkon_fs_path_info_basename_from_path(zend_string *path)
{
	const char *start = ZSTR_VAL(path);
	size_t len = ZSTR_LEN(path);
	size_t i;

	while (len > 0 && start[len - 1] == '/') {
		len--;
	}
	for (i = len; i > 0; i--) {
		if (start[i - 1] == '/') {
			return zend_string_init(start + i, len - i, 0);
		}
	}

	return zend_string_init(start, len, 0);
}

static zend_string *raidkon_fs_path_info_alias_resolve(zend_string *path)
{
	zval arg, resolved;

	if (!raidkon_fs_alias_registry_ce) {
		return zend_string_copy(path);
	}

	ZVAL_STR_COPY(&arg, path);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_alias_registry_ce, "resolve", &arg, 1, &resolved) != SUCCESS) {
		zval_ptr_dtor(&arg);
		return zend_string_copy(path);
	}
	zval_ptr_dtor(&arg);
	if (Z_TYPE(resolved) != IS_STRING) {
		zval_ptr_dtor(&resolved);
		return zend_string_copy(path);
	}

	return zend_string_copy(Z_STR(resolved));
}

static bool raidkon_fs_path_info_parse_url(zend_string *url, zval *out)
{
	zval func, arg, ret;

	ZVAL_UNDEF(out);
	ZVAL_STRING(&func, "parse_url");
	ZVAL_STR_COPY(&arg, url);
	if (call_user_function(CG(function_table), NULL, &func, &ret, 1, &arg) != SUCCESS
		|| Z_TYPE(ret) != IS_ARRAY) {
		zval_ptr_dtor(&func);
		zval_ptr_dtor(&arg);
		zval_ptr_dtor(&ret);
		return 0;
	}
	zval_ptr_dtor(&func);
	zval_ptr_dtor(&arg);
	ZVAL_COPY(out, &ret);
	zval_ptr_dtor(&ret);

	return 1;
}

static void raidkon_fs_path_info_populate(raidkon_fs_path_info_object *info)
{
	zval path_str_zv, norm_zv, abs_arg;
	zend_string *path_str, *basename;
	const char *dot;

	raidkon_fs_path_info_release_cached(info);

	if (Z_ISUNDEF(info->path) || Z_TYPE(info->path) != IS_OBJECT) {
		return;
	}

	zend_call_method_with_0_params(
		Z_OBJ(info->path), Z_OBJCE(info->path), NULL, "getPath", &path_str_zv);
	if (EG(exception) || Z_TYPE(path_str_zv) != IS_STRING) {
		zval_ptr_dtor(&path_str_zv);
		return;
	}
	path_str = Z_STR(path_str_zv);
	info->absolute = raidkon_fs_path_info_string_is_absolute(path_str);

	{
		zend_string *resolved = raidkon_fs_path_info_alias_resolve(path_str);

		basename = NULL;
		if (resolved && ZSTR_LEN(resolved) > 0) {
			basename = raidkon_fs_path_info_basename_from_path(resolved);
		}
		if (resolved) {
			zend_string_release(resolved);
		}
	}
	if (basename && ZSTR_LEN(basename) > 0) {
		info->basename = zend_string_copy(basename);
		dot = strrchr(ZSTR_VAL(basename), '.');
		if (dot && dot != ZSTR_VAL(basename)) {
			info->filename = zend_string_init(ZSTR_VAL(basename), (size_t) (dot - ZSTR_VAL(basename)), 0);
			info->extension = zend_string_init(dot + 1, ZSTR_LEN(basename) - (size_t) (dot - ZSTR_VAL(basename)) - 1, 0);
		} else {
			info->filename = zend_string_copy(basename);
		}
	}
	if (basename) {
		zend_string_release(basename);
	}
	zval_ptr_dtor(&path_str_zv);

	ZVAL_TRUE(&abs_arg);
	zend_call_method_with_1_params(
		Z_OBJ(info->path), Z_OBJCE(info->path), NULL, "getNormalize", &norm_zv, &abs_arg);
	if (EG(exception) || Z_TYPE(norm_zv) != IS_STRING) {
		zval_ptr_dtor(&norm_zv);
		return;
	}

	zval parsed;

	if (!raidkon_fs_path_info_parse_url(Z_STR(norm_zv), &parsed)) {
		zval_ptr_dtor(&norm_zv);
		return;
	}
	zval_ptr_dtor(&norm_zv);

	{
		zval *zv = zend_hash_str_find(Z_ARRVAL(parsed), "scheme", sizeof("scheme") - 1);
		if (zv && Z_TYPE_P(zv) == IS_STRING) {
			info->scheme = raidkon_fs_path_info_optional_copy(Z_STR_P(zv));
		}
		zv = zend_hash_str_find(Z_ARRVAL(parsed), "host", sizeof("host") - 1);
		if (zv && Z_TYPE_P(zv) == IS_STRING) {
			info->host = raidkon_fs_path_info_optional_copy(Z_STR_P(zv));
		}
		zv = zend_hash_str_find(Z_ARRVAL(parsed), "user", sizeof("user") - 1);
		if (zv && Z_TYPE_P(zv) == IS_STRING) {
			info->user = raidkon_fs_path_info_optional_copy(Z_STR_P(zv));
		}
		zv = zend_hash_str_find(Z_ARRVAL(parsed), "pass", sizeof("pass") - 1);
		if (zv && Z_TYPE_P(zv) == IS_STRING) {
			info->password = raidkon_fs_path_info_optional_copy(Z_STR_P(zv));
		}
		zv = zend_hash_str_find(Z_ARRVAL(parsed), "port", sizeof("port") - 1);
		if (zv) {
			info->port = zval_get_long(zv);
			info->has_port = 1;
		}
	}
	zval_ptr_dtor(&parsed);
}

static zend_object *raidkon_fs_path_info_create_obj(zend_class_entry *ce)
{
	raidkon_fs_path_info_object *obj = zend_object_alloc(sizeof(raidkon_fs_path_info_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	ZVAL_UNDEF(&obj->path);
	obj->basename = NULL;
	obj->extension = NULL;
	obj->filename = NULL;
	obj->scheme = NULL;
	obj->host = NULL;
	obj->user = NULL;
	obj->password = NULL;
	obj->has_port = 0;
	obj->absolute = 0;
	obj->std.handlers = &raidkon_fs_path_info_handlers;

	return &obj->std;
}

static void raidkon_fs_path_info_free_obj(zend_object *obj)
{
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(obj);

	if (!Z_ISUNDEF(info->path)) {
		zval_ptr_dtor(&info->path);
	}
	raidkon_fs_path_info_release_cached(info);
	zend_object_std_dtor(obj);
}

static void raidkon_fs_path_init_from_string(zend_object *obj, zend_string *path)
{
	raidkon_fs_path_object *path_obj = raidkon_fs_path_from_obj(obj);

	if (path_obj->path) {
		zend_string_release(path_obj->path);
	}
	path_obj->path = zend_string_init(ZSTR_VAL(path), ZSTR_LEN(path), 0);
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

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_path_info_dirname, 0, 0, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, levels, IS_LONG, 0, "1")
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

	ZVAL_STR_COPY(&args[0], obj->path);
	if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\path\\normalize", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);

	if (absolute) {
		zval abs_in, abs_out, res_out;

		ZVAL_COPY(&abs_in, &ret);
		if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\path\\absolute", &abs_in, 1, &abs_out) != SUCCESS) {
			zval_ptr_dtor(&abs_in);
			zval_ptr_dtor(&ret);
			RETURN_THROWS();
		}
		zval_ptr_dtor(&abs_in);
		ZVAL_COPY(&abs_in, &abs_out);
		if (raidkon_spl_fs_call_ns_func("raidkon\\unified\\fs\\handler\\alias\\resolve", &abs_in, 1, &res_out) != SUCCESS) {
			zval_ptr_dtor(&abs_out);
			zval_ptr_dtor(&ret);
			RETURN_THROWS();
		}
		zval_ptr_dtor(&abs_out);
		zval_ptr_dtor(&ret);
		RETURN_COPY_VALUE(&res_out);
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
	zval path_str, resolve_arg, fs, list_iter, current, basename;
	zend_class_entry *list_ce;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getPath", &path_str);
	if (EG(exception) || Z_TYPE(path_str) != IS_STRING) {
		zval_ptr_dtor(&path_str);
		RETURN_THROWS();
	}

	if (!raidkon_fs_fs_registry_ce) {
		zval_ptr_dtor(&path_str);
		array_init(return_value);
		return;
	}

	ZVAL_OBJ_COPY(&resolve_arg, Z_OBJ_P(ZEND_THIS));
	if (raidkon_spl_fs_call_static_method(raidkon_fs_fs_registry_ce, "resolve", &resolve_arg, 1, &fs) != SUCCESS
		|| Z_TYPE(fs) != IS_OBJECT) {
		zval_ptr_dtor(&resolve_arg);
		zval_ptr_dtor(&fs);
		zval_ptr_dtor(&path_str);
		array_init(return_value);
		return;
	}
	zval_ptr_dtor(&resolve_arg);

	zend_call_method_with_1_params(
		Z_OBJ(fs), Z_OBJCE(fs), NULL, "entities", &list_iter, &path_str);
	zval_ptr_dtor(&fs);
	zval_ptr_dtor(&path_str);
	if (EG(exception) || Z_TYPE(list_iter) != IS_OBJECT) {
		zval_ptr_dtor(&list_iter);
		array_init(return_value);
		return;
	}

	array_init(return_value);
	add_index_str(return_value, 0, zend_string_init(".", 1, 0));
	add_index_str(return_value, 1, zend_string_init("..", 2, 0));

	list_ce = raidkon_fs_list_iterator_lookup_ce();
	if (!list_ce || !instanceof_function(Z_OBJCE(list_iter), list_ce)) {
		zval_ptr_dtor(&list_iter);
		return;
	}

	zend_call_method_with_0_params(Z_OBJ(list_iter), Z_OBJCE(list_iter), NULL, "rewind", NULL);
	while (1) {
		zval valid;

		zend_call_method_with_0_params(Z_OBJ(list_iter), Z_OBJCE(list_iter), NULL, "valid", &valid);
		if (EG(exception) || Z_TYPE(valid) != IS_TRUE) {
			zval_ptr_dtor(&valid);
			break;
		}
		zval_ptr_dtor(&valid);

		zend_call_method_with_0_params(Z_OBJ(list_iter), Z_OBJCE(list_iter), NULL, "current", &current);
		if (EG(exception) || Z_TYPE(current) != IS_OBJECT) {
			zval_ptr_dtor(&current);
			break;
		}

		zend_call_method_with_0_params(Z_OBJ(current), Z_OBJCE(current), NULL, "basename", &basename);
		zval_ptr_dtor(&current);
		if (EG(exception) || Z_TYPE(basename) != IS_STRING) {
			zval_ptr_dtor(&basename);
			break;
		}

		add_next_index_zval(return_value, &basename);
		zend_call_method_with_0_params(Z_OBJ(list_iter), Z_OBJCE(list_iter), NULL, "next", NULL);
	}
	zval_ptr_dtor(&list_iter);
}

PHP_METHOD(Path, iterator)
{
	zval *option = NULL;
	zval iter_opt;
	zval filter_zv;
	zend_class_entry *entities_ce;
	zend_class_entry *filtered_ce;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(option, raidkon_fs_entities_option_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_bootstrap_spl_classes();

	if (!option) {
		object_init_ex(&iter_opt, raidkon_fs_entities_option_ce);
		option = &iter_opt;
	}

	entities_ce = raidkon_fs_entities_iterator_ce_resolve();
	if (!entities_ce) {
		if (option == &iter_opt) {
			zval_ptr_dtor(&iter_opt);
		}
		zend_throw_error(NULL, "EntitiesIterator class is not available");
		RETURN_THROWS();
	}

	object_init_ex(return_value, entities_ce);
	zend_call_method_with_2_params(
		Z_OBJ_P(return_value), entities_ce, NULL, "__construct", NULL, ZEND_THIS, option);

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

	filtered_ce = raidkon_fs_filtered_iterator_ce_resolve();
	if (!filtered_ce) {
		zval_ptr_dtor(&filter_zv);
		zend_throw_error(NULL, "FilteredIterator class is not available");
		RETURN_THROWS();
	}

	{
		zval filtered;
		object_init_ex(&filtered, filtered_ce);
		zend_call_method_with_2_params(
			Z_OBJ(filtered), filtered_ce, NULL, "__construct", NULL, return_value, &filter_zv);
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
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!Z_ISUNDEF(info->path)) {
		zval_ptr_dtor(&info->path);
	}
	ZVAL_COPY(&info->path, path);
	raidkon_fs_path_info_populate(info);
}

PHP_METHOD(PathInfo, getPath)
{
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_ISUNDEF(info->path)) {
		RETURN_NULL();
	}
	RETURN_OBJ_COPY(Z_OBJ(info->path));
}

PHP_METHOD(PathInfo, isAbsolute)
{
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(info->absolute);
}

PHP_METHOD(PathInfo, getDirname)
{
	zend_long levels = 1;
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_str_zv, args[2], dirname_zv, resolved_zv;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(levels)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_ISUNDEF(info->path) || Z_TYPE(info->path) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_call_method_with_0_params(
		Z_OBJ(info->path), Z_OBJCE(info->path), NULL, "getPath", &path_str_zv);
	if (EG(exception) || Z_TYPE(path_str_zv) != IS_STRING) {
		zval_ptr_dtor(&path_str_zv);
		RETURN_NULL();
	}

	ZVAL_COPY(&args[0], &path_str_zv);
	ZVAL_LONG(&args[1], levels);
	if (raidkon_spl_fs_call_ns_func("dirname", args, 2, &dirname_zv) != SUCCESS) {
		zval_ptr_dtor(&path_str_zv);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&path_str_zv);

	ZVAL_COPY(&args[0], &dirname_zv);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_alias_registry_ce, "resolve", args, 1, &resolved_zv) != SUCCESS) {
		zval_ptr_dtor(&dirname_zv);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&dirname_zv);
	if (Z_TYPE(resolved_zv) != IS_STRING || Z_STRLEN(resolved_zv) == 0) {
		zval_ptr_dtor(&resolved_zv);
		RETURN_NULL();
	}
	RETURN_COPY_VALUE(&resolved_zv);
}

#define RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(method, member) \
	PHP_METHOD(PathInfo, method) \
	{ \
		raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS)); \
		if (!info->member) { \
			RETURN_NULL(); \
		} \
		RETURN_STR_COPY(info->member); \
	}

RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getBasename, basename)
RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getExtension, extension)
RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getFilename, filename)
RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getScheme, scheme)
RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getHost, host)
RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getUser, user)
RAIDKON_FS_PATH_INFO_RETURN_OPTIONAL_STR(getPassword, password)

PHP_METHOD(PathInfo, getPort)
{
	raidkon_fs_path_info_object *info = raidkon_fs_path_info_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!info->has_port) {
		RETURN_NULL();
	}
	RETURN_LONG(info->port);
}

static const zend_function_entry raidkon_fs_path_info_methods[] = {
	PHP_ME(PathInfo, __construct, arginfo_raidkon_fs_path_info_ctor, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, isAbsolute, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getDirname, arginfo_raidkon_fs_path_info_dirname, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getBasename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getExtension, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getFilename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getScheme, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getHost, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getPort, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getUser, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(PathInfo, getPassword, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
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
