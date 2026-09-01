/*
 * PHP bindings for FS C API (thin layer over canonical registry).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_interfaces.h"
#include "internal.h"
#include "api.h"
#include "native.h"
#include "mount_registry.h"

typedef struct {
	bool recursive;
	raidkon_fs_path_t *path;
	raidkon_fs_tree_iter_t *tree;
	zend_array *children;
	size_t index;
} raidkon_fs_handler_iter_t;

static raidkon_fs_handler_iter_t *raidkon_fs_handler_iter_from_handle(zend_long handle)
{
	if (handle <= 0) {
		return NULL;
	}

	return (raidkon_fs_handler_iter_t *) (uintptr_t) handle;
}

static void raidkon_fs_handler_iter_free(raidkon_fs_handler_iter_t *iter)
{
	if (!iter) {
		return;
	}
	if (iter->tree) {
		raidkon_fs_tree_iter_free(iter->tree);
		iter->tree = NULL;
	}
	if (iter->children) {
		zend_array_release(iter->children);
		iter->children = NULL;
	}
	if (iter->path) {
		raidkon_fs_path_release(iter->path);
		iter->path = NULL;
	}
	efree(iter);
}

static bool raidkon_fs_handler_iter_is_valid(raidkon_fs_handler_iter_t *iter)
{
	if (!iter) {
		return 0;
	}
	if (iter->recursive) {
		return iter->tree && raidkon_fs_tree_iter_valid(iter->tree);
	}
	if (!iter->children) {
		return 0;
	}

	return iter->index < zend_hash_num_elements(iter->children);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_register, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, mount, IS_STRING, 0)
	ZEND_ARG_INFO(0, dest)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, replace, _IS_BOOL, 0, "true")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, default, IS_STRING, 1, "null")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_unregister, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, mount, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_clear, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_has, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, mount, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_list, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_get, 0, 1, IS_ARRAY, 1)
	ZEND_ARG_TYPE_INFO(0, mount, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_alias_resolve, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_unified_fs_alias_present, 0, 0, 1)
	ZEND_ARG_INFO(0, value)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_path_absolute, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_path_normalize, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_matches_mount_or_stream, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_fs_alias_register)
{
	zend_string *mount;
	zval *dest_zv;
	zend_bool replace = 1;
	zend_string *default_stream = NULL;
	const char **streams = NULL;
	size_t stream_count = 0;
	zend_string *key;
	zval *value;

	ZEND_PARSE_PARAMETERS_START(2, 4)
		Z_PARAM_STR(mount)
		Z_PARAM_ZVAL(dest_zv)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(replace)
		Z_PARAM_STR_OR_NULL(default_stream)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(dest_zv) == IS_STRING) {
		stream_count = 1;
		streams = emalloc(sizeof(char *));
		streams[0] = Z_STRVAL_P(dest_zv);
	} else if (Z_TYPE_P(dest_zv) == IS_ARRAY) {
		stream_count = zend_hash_num_elements(Z_ARRVAL_P(dest_zv));
		if (stream_count == 0) {
			zend_error(E_WARNING, "raidkon_fs_alias_register: dest must not be empty");
			return;
		}
		streams = emalloc(stream_count * sizeof(char *));
		stream_count = 0;
		ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(dest_zv), key, value) {
			if (Z_TYPE_P(value) != IS_STRING) {
				zend_type_error("raidkon_fs_alias_register(): dest array must contain only strings");
				efree(streams);
				return;
			}
			streams[stream_count++] = Z_STRVAL_P(value);
		} ZEND_HASH_FOREACH_END();
	} else {
		zend_type_error("raidkon_fs_alias_register(): dest must be of type string|array");
		return;
	}

	raidkon_fs_alias_register(
		ZSTR_VAL(mount),
		streams,
		stream_count,
		replace != 0,
		default_stream ? ZSTR_VAL(default_stream) : NULL
	);
	efree(streams);
}

PHP_FUNCTION(raidkon_unified_fs_alias_unregister)
{
	zend_string *mount;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mount)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_fs_alias_unregister(ZSTR_VAL(mount));
}

PHP_FUNCTION(raidkon_unified_fs_alias_clear)
{
	ZEND_PARSE_PARAMETERS_NONE();
	raidkon_fs_alias_clear();
}

PHP_FUNCTION(raidkon_unified_fs_alias_has)
{
	zend_string *mount;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mount)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_fs_alias_has(ZSTR_VAL(mount)));
}

PHP_FUNCTION(raidkon_unified_fs_alias_list)
{
	zend_array *list;

	ZEND_PARSE_PARAMETERS_NONE();
	list = raidkon_fs_alias_list();
	if (!list) {
		RETURN_EMPTY_ARRAY();
	}
	RETURN_ARR(list);
}

PHP_FUNCTION(raidkon_unified_fs_alias_get)
{
	zend_string *mount;
	zend_array *streams;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mount)
	ZEND_PARSE_PARAMETERS_END();

	streams = raidkon_fs_alias_get(ZSTR_VAL(mount));
	if (!streams) {
		RETURN_NULL();
	}
	RETURN_ARR(streams);
}

PHP_FUNCTION(raidkon_unified_fs_alias_resolve)
{
	zend_string *path, *resolved;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	resolved = raidkon_fs_resolve(path);
	RETURN_STR(resolved);
}

PHP_FUNCTION(raidkon_unified_fs_alias_present)
{
	zval *value;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(value)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(return_value, value);
	raidkon_unified_fs_alias_present_zval(return_value);
}

PHP_FUNCTION(raidkon_unified_fs_path_absolute)
{
	zend_string *path, *resolved;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	resolved = raidkon_fs_resolve_mount_path(path);
	RETURN_STR(resolved);
}

PHP_FUNCTION(raidkon_unified_fs_path_normalize)
{
	zend_string *path, *resolved;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	resolved = raidkon_fs_normalize_mount_path(path);
	RETURN_STR(resolved);
}

PHP_FUNCTION(raidkon_unified_fs_matches_mount_or_stream)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_fs_matches_mount_or_stream(ZSTR_VAL(path), ZSTR_LEN(path)));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_register, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, prefix, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, handler, IS_OBJECT, 0)
	ZEND_ARG_TYPE_INFO(0, priority, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_unregister, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, handler, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_unregister_by_prefix, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, prefix, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_clear, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_has, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, prefix, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_list, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_get, 0, 1, IS_OBJECT, 1)
	ZEND_ARG_TYPE_INFO(0, pathPrefix, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_unified_fs_handler_resolve, 0, 1, raidkon\\unified\\fs\\FsInterface, 0)
	ZEND_ARG_OBJ_INFO(0, path, raidkon\\unified\\fs\\PathInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_unified_fs_handler_native, 0, 0, raidkon\\unified\\fs\\FsInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_iter_create, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, recursive, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, skipDotDirs, _IS_BOOL, 0, "true")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_iter_release, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, handler, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_iter_valid, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, handler, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_iter_current, 0, 1, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, handler, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_handler_iter_next, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, handler, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_fs_handler_register)
{
	zend_string *prefix;
	zval *handler;
	zend_long priority = 0;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(prefix)
		Z_PARAM_OBJECT(handler)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(priority)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_fs_handler_register(ZSTR_VAL(prefix), handler, (int) priority);
}

PHP_FUNCTION(raidkon_unified_fs_handler_unregister)
{
	zval *handler;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(handler)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_fs_handler_unregister(handler);
}

PHP_FUNCTION(raidkon_unified_fs_handler_unregister_by_prefix)
{
	zend_string *prefix;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(prefix)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_fs_handler_unregister_by_prefix(ZSTR_VAL(prefix));
}

PHP_FUNCTION(raidkon_unified_fs_handler_clear)
{
	ZEND_PARSE_PARAMETERS_NONE();
	raidkon_fs_registry_clear();
}

PHP_FUNCTION(raidkon_unified_fs_handler_has)
{
	zend_string *prefix;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(prefix)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_fs_handler_has(ZSTR_VAL(prefix)));
}

PHP_FUNCTION(raidkon_unified_fs_handler_list)
{
	zend_array *list;

	ZEND_PARSE_PARAMETERS_NONE();
	list = raidkon_fs_handler_list();
	if (!list) {
		RETURN_EMPTY_ARRAY();
	}
	RETURN_ARR(list);
}

PHP_FUNCTION(raidkon_unified_fs_handler_get)
{
	zend_string *prefix;
	zval handler;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(prefix)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_handler_get_zval(ZSTR_VAL(prefix), &handler)) {
		RETURN_NULL();
	}
	RETVAL_OBJ_COPY(Z_OBJ(handler));
	zval_ptr_dtor(&handler);
}

PHP_FUNCTION(raidkon_unified_fs_handler_resolve)
{
	zval *path_obj;
	zval path_zv;
	zval handler;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(path_obj)
	ZEND_PARSE_PARAMETERS_END();

	zend_call_method(
		Z_OBJ_P(path_obj),
		Z_OBJCE_P(path_obj),
		NULL,
		"getpath",
		sizeof("getpath") - 1,
		&path_zv,
		0,
		NULL,
		NULL
	);
	if (Z_TYPE(path_zv) != IS_STRING) {
		zval_ptr_dtor(&path_zv);
		zend_type_error("PathInterface::getPath() must return string");
		RETURN_THROWS();
	}

	raidkon_fs_handler_resolve_present(Z_STR(path_zv), &handler);
	zval_ptr_dtor(&path_zv);
	RETVAL_OBJ_COPY(Z_OBJ(handler));
	zval_ptr_dtor(&handler);
}

PHP_FUNCTION(raidkon_unified_fs_handler_native)
{
	zval handler;

	ZEND_PARSE_PARAMETERS_NONE();

	raidkon_fs_native_handler_zval(&handler);
	if (Z_TYPE(handler) != IS_OBJECT) {
		zval_ptr_dtor(&handler);
		zend_throw_error(NULL, "NativeFs handler is not available");
		RETURN_THROWS();
	}

	RETVAL_OBJ_COPY(Z_OBJ(handler));
	zval_ptr_dtor(&handler);
}

PHP_FUNCTION(raidkon_unified_fs_handler_iter_create)
{
	zend_string *path;
	bool recursive = 0;
	bool skip_dot_dirs = 1;
	raidkon_fs_handler_iter_t *iter;

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(recursive)
		Z_PARAM_BOOL(skip_dot_dirs)
	ZEND_PARSE_PARAMETERS_END();

	iter = ecalloc(1, sizeof(*iter));
	iter->path = raidkon_fs_path_new(path);
	if (!iter->path) {
		efree(iter);
		RETURN_LONG(0);
	}

	raidkon_fs_path_set_skip_dot_dirs(iter->path, skip_dot_dirs);
	raidkon_fs_path_set_recursive(iter->path, recursive);
	raidkon_fs_path_set_read_mode(iter->path, RAIDKON_FS_MODE_LOAD_NOW);
	iter->recursive = recursive;

	if (recursive) {
		iter->tree = raidkon_fs_tree_iter_new(iter->path);
		if (!iter->tree) {
			raidkon_fs_handler_iter_free(iter);
			RETURN_LONG(0);
		}
	} else {
		iter->children = raidkon_fs_path_list_children(iter->path);
		iter->index = 0;
	}

	RETURN_LONG((zend_long) (uintptr_t) iter);
}

PHP_FUNCTION(raidkon_unified_fs_handler_iter_release)
{
	zend_long handle;
	raidkon_fs_handler_iter_t *iter;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(handle)
	ZEND_PARSE_PARAMETERS_END();

	iter = raidkon_fs_handler_iter_from_handle(handle);
	raidkon_fs_handler_iter_free(iter);
}

PHP_FUNCTION(raidkon_unified_fs_handler_iter_valid)
{
	zend_long handle;
	raidkon_fs_handler_iter_t *iter;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(handle)
	ZEND_PARSE_PARAMETERS_END();

	iter = raidkon_fs_handler_iter_from_handle(handle);
	RETURN_BOOL(raidkon_fs_handler_iter_is_valid(iter));
}

PHP_FUNCTION(raidkon_unified_fs_handler_iter_current)
{
	zend_long handle;
	raidkon_fs_handler_iter_t *iter;
	zend_string *current;
	zval *child;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(handle)
	ZEND_PARSE_PARAMETERS_END();

	iter = raidkon_fs_handler_iter_from_handle(handle);
	if (!iter) {
		RETURN_NULL();
	}

	if (iter->recursive) {
		if (!iter->tree) {
			RETURN_NULL();
		}
		current = raidkon_fs_tree_iter_current(iter->tree);
		if (!current) {
			RETURN_NULL();
		}
		RETURN_STR(current);
	}

	if (!iter->children) {
		RETURN_NULL();
	}
	child = zend_hash_index_find(iter->children, iter->index);
	if (!child || Z_TYPE_P(child) != IS_STRING) {
		RETURN_NULL();
	}
	RETURN_STR(zend_string_copy(Z_STR_P(child)));
}

PHP_FUNCTION(raidkon_unified_fs_handler_iter_next)
{
	zend_long handle;
	raidkon_fs_handler_iter_t *iter;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(handle)
	ZEND_PARSE_PARAMETERS_END();

	iter = raidkon_fs_handler_iter_from_handle(handle);
	if (!iter) {
		return;
	}

	if (iter->recursive) {
		if (iter->tree) {
			raidkon_fs_tree_iter_next(iter->tree);
		}
		return;
	}

	iter->index++;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_mount_registry_set_primary, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_mount_registry_clear_primary, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_mount_registry_get_primary, 0, 0, IS_STRING, 1)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_fs_mount_registry_set_primary)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_mount_registry_set_primary(ZSTR_VAL(path));
}

PHP_FUNCTION(raidkon_unified_fs_mount_registry_clear_primary)
{
	ZEND_PARSE_PARAMETERS_NONE();

	raidkon_mount_registry_clear_primary();
}

PHP_FUNCTION(raidkon_unified_fs_mount_registry_get_primary)
{
	const char *primary;

	ZEND_PARSE_PARAMETERS_NONE();

	primary = raidkon_mount_registry_primary();
	if (primary == NULL || primary[0] == '\0') {
		RETURN_NULL();
	}

	RETURN_STRING(primary);
}

static const zend_function_entry raidkon_fs_binding_functions[] = {
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", register, zif_raidkon_unified_fs_alias_register, arginfo_raidkon_unified_fs_alias_register)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", unregister, zif_raidkon_unified_fs_alias_unregister, arginfo_raidkon_unified_fs_alias_unregister)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", clear, zif_raidkon_unified_fs_alias_clear, arginfo_raidkon_unified_fs_alias_clear)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", has, zif_raidkon_unified_fs_alias_has, arginfo_raidkon_unified_fs_alias_has)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", list, zif_raidkon_unified_fs_alias_list, arginfo_raidkon_unified_fs_alias_list)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", get, zif_raidkon_unified_fs_alias_get, arginfo_raidkon_unified_fs_alias_get)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", resolve, zif_raidkon_unified_fs_alias_resolve, arginfo_raidkon_unified_fs_alias_resolve)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\alias", present, zif_raidkon_unified_fs_alias_present, arginfo_raidkon_unified_fs_alias_present)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\path", absolute, zif_raidkon_unified_fs_path_absolute, arginfo_raidkon_unified_fs_path_absolute)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\path", normalize, zif_raidkon_unified_fs_path_normalize, arginfo_raidkon_unified_fs_path_normalize)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\path", matches_mount_or_stream, zif_raidkon_unified_fs_matches_mount_or_stream, arginfo_raidkon_unified_fs_matches_mount_or_stream)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", register, zif_raidkon_unified_fs_handler_register, arginfo_raidkon_unified_fs_handler_register)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", unregister, zif_raidkon_unified_fs_handler_unregister, arginfo_raidkon_unified_fs_handler_unregister)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", unregisterByPrefix, zif_raidkon_unified_fs_handler_unregister_by_prefix, arginfo_raidkon_unified_fs_handler_unregister_by_prefix)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", clear, zif_raidkon_unified_fs_handler_clear, arginfo_raidkon_unified_fs_handler_clear)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", has, zif_raidkon_unified_fs_handler_has, arginfo_raidkon_unified_fs_handler_has)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", get, zif_raidkon_unified_fs_handler_get, arginfo_raidkon_unified_fs_handler_get)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", list, zif_raidkon_unified_fs_handler_list, arginfo_raidkon_unified_fs_handler_list)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", resolve, zif_raidkon_unified_fs_handler_resolve, arginfo_raidkon_unified_fs_handler_resolve)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\registry", native, zif_raidkon_unified_fs_handler_native, arginfo_raidkon_unified_fs_handler_native)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\mount\\registry", setPrimary, zif_raidkon_unified_fs_mount_registry_set_primary, arginfo_raidkon_unified_fs_mount_registry_set_primary)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\mount\\registry", clearPrimary, zif_raidkon_unified_fs_mount_registry_clear_primary, arginfo_raidkon_unified_fs_mount_registry_clear_primary)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\mount\\registry", getPrimary, zif_raidkon_unified_fs_mount_registry_get_primary, arginfo_raidkon_unified_fs_mount_registry_get_primary)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\native\\iterator", create, zif_raidkon_unified_fs_handler_iter_create, arginfo_raidkon_unified_fs_handler_iter_create)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\native\\iterator", release, zif_raidkon_unified_fs_handler_iter_release, arginfo_raidkon_unified_fs_handler_iter_release)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\native\\iterator", valid, zif_raidkon_unified_fs_handler_iter_valid, arginfo_raidkon_unified_fs_handler_iter_valid)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\native\\iterator", current, zif_raidkon_unified_fs_handler_iter_current, arginfo_raidkon_unified_fs_handler_iter_current)
	ZEND_NS_NAMED_FE("raidkon\\unified\\fs\\handler\\native\\iterator", next, zif_raidkon_unified_fs_handler_iter_next, arginfo_raidkon_unified_fs_handler_iter_next)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_fs_native, 0, 2, IS_MIXED, 1)
	ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, args, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_fs_native)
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
			for (uint32_t i = 0; i < num_args; i++) {
				zval_ptr_dtor(&stack_args[i]);
			}
			RETURN_FALSE;
		}
		ZVAL_COPY(&stack_args[num_args], item);
		num_args++;
	} ZEND_HASH_FOREACH_END();

	if (!raidkon_unified_orig_call(ZSTR_VAL(internal), stack_args, num_args, return_value)) {
		for (uint32_t i = 0; i < num_args; i++) {
			zval_ptr_dtor(&stack_args[i]);
		}
		RETURN_FALSE;
	}

	for (uint32_t i = 0; i < num_args; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}
}

static const zend_function_entry raidkon_fs_native_functions[] = {
	ZEND_FE(raidkon_unified_fs_native, arginfo_raidkon_unified_fs_native)
	ZEND_FE_END
};

void raidkon_fs_binding_register_functions(void)
{
	zend_register_functions(NULL, raidkon_fs_binding_functions, NULL, MODULE_PERSISTENT);
	zend_register_functions(NULL, raidkon_fs_native_functions, NULL, MODULE_PERSISTENT);
}
