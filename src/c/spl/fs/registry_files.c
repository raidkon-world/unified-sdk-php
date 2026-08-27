#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

zend_class_entry *raidkon_fs_registry_entry_ce;
zend_class_entry *raidkon_fs_registry_files_ce;

typedef struct {
	bool is_dir;
	zend_string *path;
	zend_long uid;
	zend_long gid;
	zend_long mode;
	zend_long size_bytes;
	zend_object std;
} raidkon_fs_registry_entry_object;

typedef struct {
	zval entries;
	zend_object std;
} raidkon_fs_registry_files_object;

static zend_object_handlers raidkon_fs_registry_entry_handlers;
static zend_object_handlers raidkon_fs_registry_files_handlers;

static inline raidkon_fs_registry_entry_object *raidkon_fs_registry_entry_from_obj(zend_object *obj)
{
	return (raidkon_fs_registry_entry_object *)((char *)obj - XtOffsetOf(raidkon_fs_registry_entry_object, std));
}

static inline raidkon_fs_registry_files_object *raidkon_fs_registry_files_from_obj(zend_object *obj)
{
	return (raidkon_fs_registry_files_object *)((char *)obj - XtOffsetOf(raidkon_fs_registry_files_object, std));
}

static zend_object *raidkon_fs_registry_entry_create_obj(zend_class_entry *ce)
{
	raidkon_fs_registry_entry_object *entry;

	entry = ecalloc(1, sizeof(*entry));
	zend_object_std_init(&entry->std, ce);
	object_properties_init(&entry->std, ce);
	entry->is_dir = 0;
	entry->path = NULL;
	entry->uid = 0;
	entry->gid = 0;
	entry->mode = 0;
	entry->size_bytes = 0;
	entry->std.handlers = &raidkon_fs_registry_entry_handlers;

	return &entry->std;
}

static void raidkon_fs_registry_entry_free_obj(zend_object *obj)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(obj);

	if (entry->path) {
		zend_string_release(entry->path);
	}
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_fs_registry_files_create_obj(zend_class_entry *ce)
{
	raidkon_fs_registry_files_object *registry;

	registry = ecalloc(1, sizeof(*registry));
	zend_object_std_init(&registry->std, ce);
	object_properties_init(&registry->std, ce);
	array_init(&registry->entries);
	registry->std.handlers = &raidkon_fs_registry_files_handlers;

	return &registry->std;
}

static void raidkon_fs_registry_files_free_obj(zend_object *obj)
{
	raidkon_fs_registry_files_object *registry = raidkon_fs_registry_files_from_obj(obj);

	zval_ptr_dtor(&registry->entries);
	zend_object_std_dtor(obj);
}

static zval raidkon_fs_registry_entry_make(
	bool is_dir,
	zend_string *path,
	zend_long uid,
	zend_long gid,
	zend_long mode,
	zend_long size_bytes
)
{
	raidkon_fs_registry_entry_object *entry;
	zval obj;

	object_init_ex(&obj, raidkon_fs_registry_entry_ce);
	entry = raidkon_fs_registry_entry_from_obj(Z_OBJ(obj));
	entry->is_dir = is_dir;
	entry->path = zend_string_copy(path);
	entry->uid = uid;
	entry->gid = gid;
	entry->mode = mode & 07777;
	entry->size_bytes = size_bytes;

	return obj;
}

static zend_object *raidkon_fs_registry_entry_type_case(bool is_dir)
{
	return zend_enum_get_case_cstr(
		raidkon_fs_registry_entry_type_ce,
		is_dir ? "Dir" : "File"
	);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_registry_files_add_dir, 0, 4, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, user, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, group, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, sizeBytes, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_registry_files_add_file, 0, 5, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, user, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, group, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, sizeBytes, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_registry_files_all, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(RegistryEntry, getType)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_object *case_obj = raidkon_fs_registry_entry_type_case(entry->is_dir);

	if (case_obj) {
		RETURN_OBJ_COPY(case_obj);
	}
	RETURN_NULL();
}

PHP_METHOD(RegistryEntry, getPath)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	if (!entry->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(entry->path);
}

PHP_METHOD(RegistryEntry, getUid)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_LONG(entry->uid);
}

PHP_METHOD(RegistryEntry, getGid)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_LONG(entry->gid);
}

PHP_METHOD(RegistryEntry, getMode)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_LONG(entry->mode);
}

PHP_METHOD(RegistryEntry, getSizeBytes)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_LONG(entry->size_bytes);
}

PHP_METHOD(RegistryEntry, isDir)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(entry->is_dir);
}

PHP_METHOD(RegistryEntry, isFile)
{
	raidkon_fs_registry_entry_object *entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(!entry->is_dir);
}

PHP_METHOD(RegistryFiles, addDir)
{
	zend_string *path;
	zend_long user, group, mode;
	zend_long size_bytes = 0;
	raidkon_fs_registry_files_object *registry = raidkon_fs_registry_files_from_obj(Z_OBJ_P(ZEND_THIS));
	zval entry;

	ZEND_PARSE_PARAMETERS_START(4, 5)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(user)
		Z_PARAM_LONG(group)
		Z_PARAM_LONG(mode)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(size_bytes)
	ZEND_PARSE_PARAMETERS_END();

	entry = raidkon_fs_registry_entry_make(1, path, user, group, mode, size_bytes);
	add_next_index_zval(&registry->entries, &entry);
}

PHP_METHOD(RegistryFiles, addFile)
{
	zend_string *path;
	zend_long user, group, mode, size_bytes;
	raidkon_fs_registry_files_object *registry = raidkon_fs_registry_files_from_obj(Z_OBJ_P(ZEND_THIS));
	zval entry;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(user)
		Z_PARAM_LONG(group)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(size_bytes)
	ZEND_PARSE_PARAMETERS_END();

	entry = raidkon_fs_registry_entry_make(0, path, user, group, mode, size_bytes);
	add_next_index_zval(&registry->entries, &entry);
}

PHP_METHOD(RegistryFiles, all)
{
	raidkon_fs_registry_files_object *registry = raidkon_fs_registry_files_from_obj(Z_OBJ_P(ZEND_THIS));
	zval *entry_zv;

	array_init(return_value);
	if (Z_TYPE(registry->entries) != IS_ARRAY) {
		return;
	}
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(registry->entries), entry_zv) {
		Z_ADDREF_P(entry_zv);
		add_next_index_zval(return_value, entry_zv);
	} ZEND_HASH_FOREACH_END();
}

static const zend_function_entry raidkon_fs_registry_entry_methods[] = {
	PHP_ME(RegistryEntry, getType, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, getUid, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, getGid, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, getMode, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, getSizeBytes, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, isDir, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryEntry, isFile, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

bool raidkon_fs_registry_files_collect(
	zend_object *registry_obj,
	raidkon_fs_registry_files_collect_fn fn,
	void *ctx
)
{
	raidkon_fs_registry_files_object *registry = raidkon_fs_registry_files_from_obj(registry_obj);
	zval *entry_zv;

	if (Z_TYPE(registry->entries) != IS_ARRAY || fn == NULL) {
		return 0;
	}
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(registry->entries), entry_zv) {
		raidkon_fs_registry_entry_object *entry;

		if (Z_TYPE_P(entry_zv) != IS_OBJECT) {
			continue;
		}
		entry = raidkon_fs_registry_entry_from_obj(Z_OBJ_P(entry_zv));
		if (!entry->path) {
			continue;
		}
		if (!fn(entry->path, entry->is_dir, (int) entry->mode, (int) entry->uid, (int) entry->gid, (uint64_t) entry->size_bytes, ctx)) {
			return 0;
		}
	} ZEND_HASH_FOREACH_END();

	return 1;
}

static const zend_function_entry raidkon_fs_registry_files_methods[] = {
	PHP_ME(RegistryFiles, addDir, arginfo_raidkon_fs_registry_files_add_dir, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryFiles, addFile, arginfo_raidkon_fs_registry_files_add_file, ZEND_ACC_PUBLIC)
	PHP_ME(RegistryFiles, all, arginfo_raidkon_fs_registry_files_all, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_registry_files_minit(void)
{
	raidkon_fs_registry_entry_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\RegistryEntry", raidkon_fs_registry_entry_methods);
	memcpy(&raidkon_fs_registry_entry_handlers, &std_object_handlers, sizeof(zend_object_handlers));
	raidkon_fs_registry_entry_handlers.offset = XtOffsetOf(raidkon_fs_registry_entry_object, std);
	raidkon_fs_registry_entry_handlers.free_obj = raidkon_fs_registry_entry_free_obj;
	raidkon_fs_registry_entry_ce->create_object = raidkon_fs_registry_entry_create_obj;
	zend_class_implements(raidkon_fs_registry_entry_ce, 1, raidkon_fs_registry_entry_interface_ce);

	raidkon_fs_registry_files_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\RegistryFiles", raidkon_fs_registry_files_methods);
	memcpy(&raidkon_fs_registry_files_handlers, &std_object_handlers, sizeof(zend_object_handlers));
	raidkon_fs_registry_files_handlers.offset = XtOffsetOf(raidkon_fs_registry_files_object, std);
	raidkon_fs_registry_files_handlers.free_obj = raidkon_fs_registry_files_free_obj;
	raidkon_fs_registry_files_ce->create_object = raidkon_fs_registry_files_create_obj;
	zend_class_implements(raidkon_fs_registry_files_ce, 1, raidkon_fs_registry_files_interface_ce);
}

void raidkon_unified_spl_fs_registry_files_mshutdown(void)
{
}
