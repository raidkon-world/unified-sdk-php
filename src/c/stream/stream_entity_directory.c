#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_interfaces.h"
#include "stream_entity_directory.h"
#include "stream_interfaces.h"
#include "stream_enums.h"
#include "../spl/fs/fs.h"
#include "../spl/fs/polyfill/polyfill_internal.h"

#include <string.h>

zend_class_entry *raidkon_unified_entity_directory_stream_ce;

typedef struct {
	zval path;
	zval entries;
	zend_long position;
	bool closed;
	zend_object std;
} raidkon_entity_directory_stream_object;

static zend_object_handlers raidkon_entity_directory_stream_handlers;
static HashTable raidkon_entity_dir_invalidated_paths;
static bool raidkon_entity_dir_invalidated_paths_active;

static inline raidkon_entity_directory_stream_object *raidkon_entity_directory_stream_from_obj(zend_object *obj)
{
	return (raidkon_entity_directory_stream_object *)((char *)obj - XtOffsetOf(raidkon_entity_directory_stream_object, std));
}

static zend_string *raidkon_entity_dir_rtrim_slash(zend_string *path)
{
	size_t len = ZSTR_LEN(path);

	while (len > 0 && ZSTR_VAL(path)[len - 1] == '/') {
		len--;
	}

	if (len == ZSTR_LEN(path)) {
		return zend_string_copy(path);
	}

	return zend_string_init(ZSTR_VAL(path), len, 0);
}

static zend_string *raidkon_entity_dir_parent_path(zend_string *path)
{
	const char *start = ZSTR_VAL(path);
	size_t len = ZSTR_LEN(path);

	while (len > 0 && start[len - 1] == '/') {
		len--;
	}

	if (len == 0) {
		return zend_string_init(".", 1, 0);
	}

	{
		const char *slash = NULL;
		size_t i;

		for (i = len; i > 0; i--) {
			if (start[i - 1] == '/') {
				slash = start + i - 1;
				break;
			}
		}

		if (!slash) {
			return zend_string_init(".", 1, 0);
		}

		while (slash > start && slash[-1] == '/') {
			slash--;
		}

		if (slash == start) {
			return zend_string_init("/", 1, 0);
		}

		return zend_string_init(start, (size_t) (slash - start), 0);
	}
}

static void raidkon_entity_dir_mark_invalidated(zend_string *path)
{
	zval flag;

	if (!raidkon_entity_dir_invalidated_paths_active) {
		return;
	}

	ZVAL_TRUE(&flag);
	zend_hash_update(&raidkon_entity_dir_invalidated_paths, path, &flag);
}

void raidkon_unified_entity_directory_stream_invalidate_for_path_change(zend_string *path)
{
	zend_string *normalized;
	zend_string *parent;

	if (!path) {
		return;
	}

	normalized = raidkon_entity_dir_rtrim_slash(path);
	raidkon_entity_dir_mark_invalidated(normalized);

	parent = raidkon_entity_dir_parent_path(normalized);
	if (!zend_string_equals_literal(parent, ".") && !zend_string_equals(normalized, parent)) {
		zend_string *parent_norm = raidkon_entity_dir_rtrim_slash(parent);
		raidkon_entity_dir_mark_invalidated(parent_norm);
		zend_string_release(parent_norm);
	}
	zend_string_release(parent);
	zend_string_release(normalized);
}

static bool raidkon_entity_dir_is_invalidated(zend_string *path)
{
	if (!raidkon_entity_dir_invalidated_paths_active) {
		return 0;
	}

	return zend_hash_exists(&raidkon_entity_dir_invalidated_paths, path);
}

static void raidkon_entity_dir_clear_invalidated(zend_string *path)
{
	if (!raidkon_entity_dir_invalidated_paths_active) {
		return;
	}

	zend_hash_del(&raidkon_entity_dir_invalidated_paths, path);
}

static void raidkon_entity_directory_stream_free_obj(zend_object *object)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(object);

	zval_ptr_dtor(&intern->path);
	if (Z_TYPE(intern->entries) != IS_UNDEF) {
		zval_ptr_dtor(&intern->entries);
	}
	zend_object_std_dtor(object);
}

static zend_object *raidkon_entity_directory_stream_create_obj(zend_class_entry *ce)
{
	raidkon_entity_directory_stream_object *intern = zend_object_alloc(sizeof(raidkon_entity_directory_stream_object), ce);

	zend_object_std_init(&intern->std, ce);
	object_properties_init(&intern->std, ce);
	intern->std.handlers = &raidkon_entity_directory_stream_handlers;
	ZVAL_UNDEF(&intern->path);
	ZVAL_UNDEF(&intern->entries);
	intern->position = 0;
	intern->closed = 0;

	return &intern->std;
}

static zend_string *raidkon_entity_directory_stream_canonical_path(raidkon_entity_directory_stream_object *intern)
{
	zval ret;
	zend_string *canonical;

	zend_call_method_with_0_params(
		Z_OBJ(intern->path),
		Z_OBJCE(intern->path),
		NULL,
		"getPath",
		&ret
	);
	if (EG(exception) || Z_TYPE(ret) != IS_STRING) {
		zval_ptr_dtor(&ret);
		return NULL;
	}

	canonical = zend_string_copy(Z_STR(ret));
	zval_ptr_dtor(&ret);

	return canonical;
}

static void raidkon_entity_directory_stream_ensure_entries(raidkon_entity_directory_stream_object *intern)
{
	zend_string *canonical;
	uint32_t count;

	if (intern->closed) {
		return;
	}

	canonical = raidkon_entity_directory_stream_canonical_path(intern);
	if (!canonical) {
		return;
	}

	if (Z_TYPE(intern->entries) == IS_ARRAY && !raidkon_entity_dir_is_invalidated(canonical)) {
		zend_string_release(canonical);
		return;
	}

	raidkon_entity_dir_clear_invalidated(canonical);

	if (Z_TYPE(intern->entries) != IS_UNDEF) {
		zval_ptr_dtor(&intern->entries);
	}
	ZVAL_UNDEF(&intern->entries);

	if (!raidkon_polyfill_fs_spl_dir_entries(canonical, &intern->entries)) {
		if (Z_TYPE(intern->entries) != IS_UNDEF) {
			zval_ptr_dtor(&intern->entries);
		}
		ZVAL_UNDEF(&intern->entries);
		zend_string_release(canonical);
		return;
	}

	count = (Z_TYPE(intern->entries) == IS_ARRAY)
		? (uint32_t) zend_hash_num_elements(Z_ARRVAL(intern->entries))
		: 0;
	if ((zend_ulong) intern->position > count) {
		intern->position = 0;
	}

	zend_string_release(canonical);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_entity_directory_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, path, raidkon\\unified\\fs\\interfaces\\PathInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_entity_directory_invalidate, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_entity_directory_getStreamType, 0, 0, raidkon\\unified\\polyfill\\stream\\enums\\StreamType, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_entity_directory_void, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_entity_directory_bool, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_entity_directory_getUri, 0, 0, MAY_BE_STRING|MAY_BE_NULL)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_entity_directory_getWrapperType, 0, 0, MAY_BE_STRING|MAY_BE_NULL)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_entity_directory_getWrapperData, 0, 0, MAY_BE_ANY)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_entity_directory_readEntry, 0, 0, MAY_BE_STRING|MAY_BE_FALSE)
ZEND_END_ARG_INFO()

static PHP_METHOD(EntityDirectoryStream, __construct)
{
	zval *path;
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->path, path);
}

static PHP_METHOD(EntityDirectoryStream, invalidateForPathChange)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_entity_directory_stream_invalidate_for_path_change(path);
}

static PHP_METHOD(EntityDirectoryStream, getStreamType)
{
	zend_object *case_obj = zend_enum_get_case_cstr(raidkon_unified_stream_type_ce, "Directory");

	if (case_obj) {
		RETURN_OBJ_COPY(case_obj);
	}

	RETURN_NULL();
}

static PHP_METHOD(EntityDirectoryStream, close)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	intern->closed = 1;
	if (Z_TYPE(intern->entries) != IS_UNDEF) {
		zval_ptr_dtor(&intern->entries);
		ZVAL_UNDEF(&intern->entries);
	}
}

static PHP_METHOD(EntityDirectoryStream, isClosed)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(intern->closed);
}

static PHP_METHOD(EntityDirectoryStream, shouldCloseHandlerWhenResourceCloses)
{
	RETURN_TRUE;
}

static PHP_METHOD(EntityDirectoryStream, getWrapperType)
{
	RETURN_STRING("raidkon unified");
}

static PHP_METHOD(EntityDirectoryStream, getWrapperData)
{
	RETURN_NULL();
}

static PHP_METHOD(EntityDirectoryStream, getUri)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret;

	zend_call_method_with_0_params(
		Z_OBJ(intern->path),
		Z_OBJCE(intern->path),
		NULL,
		"getPath",
		&ret
	);
	if (Z_TYPE(ret) == IS_STRING || Z_TYPE(ret) == IS_NULL) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
}

static PHP_METHOD(EntityDirectoryStream, getMediaType)
{
	RETURN_NULL();
}

static PHP_METHOD(EntityDirectoryStream, readEntry)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval *entry;
	uint32_t count;

	if (intern->closed) {
		RETURN_FALSE;
	}

	raidkon_entity_directory_stream_ensure_entries(intern);
	if (Z_TYPE(intern->entries) != IS_ARRAY) {
		RETURN_FALSE;
	}

	count = (uint32_t) zend_hash_num_elements(Z_ARRVAL(intern->entries));
	if ((zend_ulong) intern->position >= count) {
		RETURN_FALSE;
	}

	entry = zend_hash_index_find(Z_ARRVAL(intern->entries), (zend_ulong) intern->position);
	intern->position++;
	if (!entry || Z_TYPE_P(entry) != IS_STRING) {
		RETURN_FALSE;
	}

	RETVAL_STR_COPY(Z_STR_P(entry));
}

static PHP_METHOD(EntityDirectoryStream, rewindDirectory)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	if (intern->closed) {
		return;
	}

	intern->position = 0;
}

static PHP_METHOD(EntityDirectoryStream, eof)
{
	raidkon_entity_directory_stream_object *intern = raidkon_entity_directory_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	uint32_t count;

	if (intern->closed) {
		RETURN_TRUE;
	}

	raidkon_entity_directory_stream_ensure_entries(intern);
	if (Z_TYPE(intern->entries) != IS_ARRAY) {
		RETURN_TRUE;
	}

	count = (uint32_t) zend_hash_num_elements(Z_ARRVAL(intern->entries));
	RETURN_BOOL((zend_ulong) intern->position >= count);
}

static const zend_function_entry raidkon_entity_directory_stream_methods[] = {
	PHP_ME(EntityDirectoryStream, __construct, arginfo_entity_directory_construct, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, invalidateForPathChange, arginfo_entity_directory_invalidate, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(EntityDirectoryStream, getStreamType, arginfo_entity_directory_getStreamType, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, close, arginfo_entity_directory_void, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, isClosed, arginfo_entity_directory_bool, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, shouldCloseHandlerWhenResourceCloses, arginfo_entity_directory_bool, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, getWrapperType, arginfo_entity_directory_getWrapperType, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, getWrapperData, arginfo_entity_directory_getWrapperData, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, getUri, arginfo_entity_directory_getUri, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, getMediaType, arginfo_entity_directory_getUri, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, readEntry, arginfo_entity_directory_readEntry, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, rewindDirectory, arginfo_entity_directory_void, ZEND_ACC_PUBLIC)
	PHP_ME(EntityDirectoryStream, eof, arginfo_entity_directory_bool, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

void raidkon_unified_stream_entity_directory_minit(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(
		ce,
		"raidkon\\unified\\polyfill\\stream\\EntityDirectoryStream",
		raidkon_entity_directory_stream_methods
	);
	raidkon_unified_entity_directory_stream_ce = zend_register_internal_class(&ce);
	raidkon_unified_entity_directory_stream_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_class_implements(
		raidkon_unified_entity_directory_stream_ce,
		1,
		raidkon_unified_polyfill_directory_stream_interface_ce
	);

	memcpy(
		&raidkon_entity_directory_stream_handlers,
		zend_get_std_object_handlers(),
		sizeof(zend_object_handlers)
	);
	raidkon_entity_directory_stream_handlers.offset = XtOffsetOf(raidkon_entity_directory_stream_object, std);
	raidkon_entity_directory_stream_handlers.free_obj = raidkon_entity_directory_stream_free_obj;
	raidkon_entity_directory_stream_handlers.clone_obj = NULL;
	raidkon_unified_entity_directory_stream_ce->create_object = raidkon_entity_directory_stream_create_obj;
}

void raidkon_unified_stream_entity_directory_rinit(void)
{
	zend_hash_init(&raidkon_entity_dir_invalidated_paths, 8, NULL, NULL, 0);
	raidkon_entity_dir_invalidated_paths_active = 1;
}

void raidkon_unified_stream_entity_directory_rshutdown(void)
{
	if (raidkon_entity_dir_invalidated_paths_active) {
		zend_hash_destroy(&raidkon_entity_dir_invalidated_paths);
		raidkon_entity_dir_invalidated_paths_active = 0;
	}
}

void raidkon_unified_stream_entity_directory_mshutdown(void)
{
	raidkon_unified_stream_entity_directory_rshutdown();
}
