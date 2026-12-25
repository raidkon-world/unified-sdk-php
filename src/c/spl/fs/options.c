#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_entities_option_ce;
zend_class_entry *raidkon_fs_iterator_option_ce;
zend_class_entry *raidkon_fs_write_option_ce;
zend_class_entry *raidkon_fs_read_option_ce;
zend_class_entry *raidkon_fs_open_option_ce;
zend_class_entry *raidkon_fs_hash_option_ce;
zend_class_entry *raidkon_fs_finder_option_ce;
zend_class_entry *raidkon_fs_dir_option_ce;
static zval *raidkon_fs_option_read_prop(zend_object *obj, const char *name, zval *rv)
{
	return zend_read_property(obj->ce, obj, name, strlen(name), 0, rv);
}

static void raidkon_fs_option_return_prop(zend_object *obj, const char *name, zval *return_value)
{
	zval rv;
	zval *prop = raidkon_fs_option_read_prop(obj, name, &rv);

	if (!prop || Z_ISUNDEF_P(prop)) {
		RETURN_NULL();
	}
	ZVAL_COPY(return_value, prop);
}

static void raidkon_fs_option_return_bool_prop(zend_object *obj, const char *name, zval *return_value)
{
	zval rv;
	zval *prop = raidkon_fs_option_read_prop(obj, name, &rv);

	RETURN_BOOL(prop && !Z_ISUNDEF_P(prop) && zend_is_true(prop));
}

static void raidkon_fs_option_return_long_prop(zend_object *obj, const char *name, zval *return_value)
{
	zval rv;
	zval *prop = raidkon_fs_option_read_prop(obj, name, &rv);

	if (!prop || Z_ISUNDEF_P(prop)) {
		RETURN_LONG(0);
	}
	RETURN_LONG(zval_get_long(prop));
}

static zend_object *raidkon_fs_option_enum_case(zend_class_entry *enum_ce, const char *case_name)
{
	if (!enum_ce) {
		return NULL;
	}

	return zend_enum_get_case_cstr(enum_ce, case_name);
}

/* --- EntitiesOption --- */

PHP_METHOD(EntitiesOption, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

PHP_METHOD(EntitiesOption, getFilter)
{
	RETURN_NULL();
}

PHP_METHOD(EntitiesOption, createIteratorOptions)
{
	object_init_ex(return_value, raidkon_fs_iterator_option_ce);
}

static const zend_function_entry raidkon_fs_entities_option_methods[] = {
	PHP_ME(EntitiesOption, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesOption, getFilter, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesOption, createIteratorOptions, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- IteratorOption --- */

PHP_METHOD(IteratorOption, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

static const zend_function_entry raidkon_fs_iterator_option_methods[] = {
	PHP_ME(IteratorOption, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- DirOption --- */

// Значения по умолчанию обязательны в arginfo: без них PHP отвечает
// «Argument #N must be passed explicitly, because the default value is not
// known» на именованные аргументы — `new DirOption(recursive: true)` падал,
// хотя C-код принимает 0 параметров и подставляет 0777/false сам.
ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_dir_option_construct, 0, 0, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, permissions, IS_LONG, 0, "0777")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, recursive, _IS_BOOL, 0, "false")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1, "null")
ZEND_END_ARG_INFO()

PHP_METHOD(DirOption, __construct)
{
	zend_long permissions = 0777;
	zend_bool recursive = 0;
	zend_object *context = NULL;
	zval context_zv;

	ZEND_PARSE_PARAMETERS_START(0, 3)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(permissions)
		Z_PARAM_BOOL(recursive)
		Z_PARAM_OBJ_OR_NULL(context)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_long(
		raidkon_fs_dir_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("permissions"), permissions);
	zend_update_property_bool(
		raidkon_fs_dir_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("recursive"), recursive);
	if (context) {
		ZVAL_OBJ(&context_zv, context);
		zend_update_property(raidkon_fs_dir_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"), &context_zv);
	} else {
		zend_update_property_null(raidkon_fs_dir_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"));
	}
}

PHP_METHOD(DirOption, getPermissions)
{
	raidkon_fs_option_return_long_prop(Z_OBJ_P(ZEND_THIS), "permissions", return_value);
}

PHP_METHOD(DirOption, isRecursive)
{
	raidkon_fs_option_return_bool_prop(Z_OBJ_P(ZEND_THIS), "recursive", return_value);
}

PHP_METHOD(DirOption, getContext)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "context", return_value);
}

static const zend_function_entry raidkon_fs_dir_option_methods[] = {
	PHP_ME(DirOption, __construct, arginfo_raidkon_fs_dir_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(DirOption, getPermissions, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(DirOption, isRecursive, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(DirOption, getContext, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ReadOption --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_read_option_construct, 0, 0, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, useIncludePath, _IS_BOOL, 0, "false")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, offset, IS_LONG, 0, "0")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, length, IS_LONG, 1, "null")
ZEND_END_ARG_INFO()

PHP_METHOD(ReadOption, __construct)
{
	zend_bool use_include_path = 0;
	zend_object *context = NULL;
	zend_long offset = 0;
	zend_long length = 0;
	zend_bool length_is_null = 1;
	zval context_zv;

	ZEND_PARSE_PARAMETERS_START(0, 4)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(use_include_path)
		Z_PARAM_OBJ_OR_NULL(context)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG_OR_NULL(length, length_is_null)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_bool(
		raidkon_fs_read_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("useIncludePath"), use_include_path);
	if (context) {
		ZVAL_OBJ(&context_zv, context);
		zend_update_property(raidkon_fs_read_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"), &context_zv);
	} else {
		zend_update_property_null(raidkon_fs_read_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"));
	}
	zend_update_property_long(raidkon_fs_read_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("offset"), offset);
	if (length_is_null) {
		zend_update_property_null(raidkon_fs_read_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("length"));
	} else {
		zend_update_property_long(raidkon_fs_read_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("length"), length);
	}
}

PHP_METHOD(ReadOption, isUseIncludePath)
{
	raidkon_fs_option_return_bool_prop(Z_OBJ_P(ZEND_THIS), "useIncludePath", return_value);
}

PHP_METHOD(ReadOption, getContext)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "context", return_value);
}

PHP_METHOD(ReadOption, getOffset)
{
	raidkon_fs_option_return_long_prop(Z_OBJ_P(ZEND_THIS), "offset", return_value);
}

PHP_METHOD(ReadOption, getLength)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "length", return_value);
}

static const zend_function_entry raidkon_fs_read_option_methods[] = {
	PHP_ME(ReadOption, __construct, arginfo_raidkon_fs_read_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ReadOption, isUseIncludePath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(ReadOption, getContext, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(ReadOption, getOffset, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(ReadOption, getLength, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- OpenOption --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_open_option_construct, 0, 0, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, useIncludePath, _IS_BOOL, 0, "false")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1, "null")
ZEND_END_ARG_INFO()

PHP_METHOD(OpenOption, __construct)
{
	zend_bool use_include_path = 0;
	zend_object *context = NULL;
	zval context_zv;

	ZEND_PARSE_PARAMETERS_START(0, 2)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(use_include_path)
		Z_PARAM_OBJ_OR_NULL(context)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_bool(
		raidkon_fs_open_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("useIncludePath"), use_include_path);
	if (context) {
		ZVAL_OBJ(&context_zv, context);
		zend_update_property(raidkon_fs_open_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"), &context_zv);
	} else {
		zend_update_property_null(raidkon_fs_open_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"));
	}
}

PHP_METHOD(OpenOption, isUseIncludePath)
{
	raidkon_fs_option_return_bool_prop(Z_OBJ_P(ZEND_THIS), "useIncludePath", return_value);
}

PHP_METHOD(OpenOption, getContext)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "context", return_value);
}

static const zend_function_entry raidkon_fs_open_option_methods[] = {
	PHP_ME(OpenOption, __construct, arginfo_raidkon_fs_open_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(OpenOption, isUseIncludePath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(OpenOption, getContext, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- HashOption --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_hash_option_construct, 0, 0, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, binary, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

PHP_METHOD(HashOption, __construct)
{
	zend_bool binary = 0;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(binary)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_bool(raidkon_fs_hash_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("binary"), binary);
}

PHP_METHOD(HashOption, isBinary)
{
	raidkon_fs_option_return_bool_prop(Z_OBJ_P(ZEND_THIS), "binary", return_value);
}

static const zend_function_entry raidkon_fs_hash_option_methods[] = {
	PHP_ME(HashOption, __construct, arginfo_raidkon_fs_hash_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(HashOption, isBinary, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- WriteOption --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_write_option_construct, 0, 0, 0)
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, mode, raidkon\\unified\\fs\\interfaces\\WriteMode, 1, "null")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, conflict, raidkon\\unified\\fs\\interfaces\\WriteConflictPolicy, 1, "null")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, createParents, raidkon\\unified\\fs\\interfaces\\CreateParentsPolicy, 1, "null")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, atomic, raidkon\\unified\\fs\\interfaces\\AtomicWriteStrategy, 1, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, lock, _IS_BOOL, 0, "false")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, context, raidkon\\unified\\stream\\interfaces\\StreamInterface, 1, "null")
ZEND_END_ARG_INFO()

PHP_METHOD(WriteOption, __construct)
{
	zend_object *mode = NULL;
	zend_object *conflict = NULL;
	zend_object *create_parents = NULL;
	zend_object *atomic = NULL;
	zend_bool lock = 0;
	zend_object *context = NULL;
	zval mode_zv, conflict_zv, create_parents_zv, atomic_zv, context_zv;

	ZEND_PARSE_PARAMETERS_START(0, 6)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(mode, raidkon_fs_write_mode_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(conflict, raidkon_fs_write_conflict_policy_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(create_parents, raidkon_fs_create_parents_policy_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(atomic, raidkon_fs_atomic_write_strategy_ce)
		Z_PARAM_BOOL(lock)
		Z_PARAM_OBJ_OR_NULL(context)
	ZEND_PARSE_PARAMETERS_END();

	if (!mode) {
		mode = raidkon_fs_option_enum_case(raidkon_fs_write_mode_ce, "Replace");
	}
	if (!conflict) {
		conflict = raidkon_fs_option_enum_case(raidkon_fs_write_conflict_policy_ce, "Overwrite");
	}
	if (!create_parents) {
		create_parents = raidkon_fs_option_enum_case(raidkon_fs_create_parents_policy_ce, "Skip");
	}
	if (!atomic) {
		atomic = raidkon_fs_option_enum_case(raidkon_fs_atomic_write_strategy_ce, "None");
	}

	ZVAL_OBJ(&mode_zv, mode);
	ZVAL_OBJ(&conflict_zv, conflict);
	ZVAL_OBJ(&create_parents_zv, create_parents);
	ZVAL_OBJ(&atomic_zv, atomic);
	zend_update_property(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("mode"), &mode_zv);
	zend_update_property(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("conflict"), &conflict_zv);
	zend_update_property(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("createParents"), &create_parents_zv);
	zend_update_property(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("atomic"), &atomic_zv);
	zend_update_property_bool(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("lock"), lock);
	if (context) {
		ZVAL_OBJ(&context_zv, context);
		zend_update_property(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"), &context_zv);
	} else {
		zend_update_property_null(raidkon_fs_write_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("context"));
	}
}

PHP_METHOD(WriteOption, getMode)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "mode", return_value);
}

PHP_METHOD(WriteOption, getConflict)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "conflict", return_value);
}

PHP_METHOD(WriteOption, getCreateParents)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "createParents", return_value);
}

PHP_METHOD(WriteOption, getAtomic)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "atomic", return_value);
}

PHP_METHOD(WriteOption, isLock)
{
	raidkon_fs_option_return_bool_prop(Z_OBJ_P(ZEND_THIS), "lock", return_value);
}

PHP_METHOD(WriteOption, getContext)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "context", return_value);
}

static const zend_function_entry raidkon_fs_write_option_methods[] = {
	PHP_ME(WriteOption, __construct, arginfo_raidkon_fs_write_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(WriteOption, getMode, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(WriteOption, getConflict, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(WriteOption, getCreateParents, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(WriteOption, getAtomic, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(WriteOption, isLock, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(WriteOption, getContext, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- FinderOption --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_finder_option_construct, 0, 0, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, markDirectories, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, sortResults, _IS_BOOL, 0, "true")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, matchLiteralWhenNoWildcards, _IS_BOOL, 0, "true")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, noBackslashEscape, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, onlyDirectories, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, stopOnReadError, _IS_BOOL, 0, "false")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, expandBraces, _IS_BOOL, 0, "false")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, root, raidkon\\unified\\fs\\interfaces\\PathInterface, 1, "null")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, base, raidkon\\unified\\fs\\interfaces\\PathInterface, 1, "null")
	ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, readMode, raidkon\\unified\\fs\\interfaces\\PathMode, 1, "null")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, skipDotDirs, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

PHP_METHOD(FinderOption, __construct)
{
	zend_bool mark_directories = 0;
	zend_bool sort_results = 1;
	zend_bool match_literal = 1;
	zend_bool no_backslash_escape = 0;
	zend_bool only_directories = 0;
	zend_bool stop_on_read_error = 0;
	zend_bool expand_braces = 0;
	zend_object *root = NULL;
	zend_object *base = NULL;
	zend_object *read_mode = NULL;
	zend_bool skip_dot_dirs = 1;
	zval read_mode_zv;

	ZEND_PARSE_PARAMETERS_START(0, 11)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(mark_directories)
		Z_PARAM_BOOL(sort_results)
		Z_PARAM_BOOL(match_literal)
		Z_PARAM_BOOL(no_backslash_escape)
		Z_PARAM_BOOL(only_directories)
		Z_PARAM_BOOL(stop_on_read_error)
		Z_PARAM_BOOL(expand_braces)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(root, raidkon_fs_path_interface_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(base, raidkon_fs_path_interface_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(read_mode, raidkon_fs_path_mode_ce)
		Z_PARAM_BOOL(skip_dot_dirs)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("markDirectories"), mark_directories);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("sortResults"), sort_results);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("matchLiteralWhenNoWildcards"), match_literal);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("noBackslashEscape"), no_backslash_escape);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("onlyDirectories"), only_directories);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("stopOnReadError"), stop_on_read_error);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("expandBraces"), expand_braces);
	if (root) {
		zval root_zv;
		ZVAL_OBJ(&root_zv, root);
		zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("root"), &root_zv);
	} else {
		zend_update_property_null(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("root"));
	}
	if (base) {
		zval base_zv;
		ZVAL_OBJ(&base_zv, base);
		zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("base"), &base_zv);
	} else {
		zend_update_property_null(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("base"));
	}
	if (!read_mode) {
		read_mode = raidkon_fs_option_enum_case(raidkon_fs_path_mode_ce, "Lazy");
	}
	ZVAL_OBJ(&read_mode_zv, read_mode);
	zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("readMode"), &read_mode_zv);
	zend_update_property_bool(
		raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("skipDotDirs"), skip_dot_dirs);
	zend_update_property_null(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("filter"));
}

#define RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(method, prop) \
	PHP_METHOD(FinderOption, method) \
	{ \
		raidkon_fs_option_return_bool_prop(Z_OBJ_P(ZEND_THIS), prop, return_value); \
	}

RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isMarkDirectories, "markDirectories")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isSortResults, "sortResults")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isMatchLiteralWhenNoWildcards, "matchLiteralWhenNoWildcards")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isNoBackslashEscape, "noBackslashEscape")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isOnlyDirectories, "onlyDirectories")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isStopOnReadError, "stopOnReadError")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isExpandBraces, "expandBraces")
RAIDKON_FS_FINDER_OPTION_BOOL_GETTER(isSkipDotDirs, "skipDotDirs")

PHP_METHOD(FinderOption, getRoot)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "root", return_value);
}

PHP_METHOD(FinderOption, setRoot)
{
	zval *path = NULL;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (path) {
		zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("root"), path);
	} else {
		zend_update_property_null(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("root"));
	}
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

PHP_METHOD(FinderOption, getBase)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "base", return_value);
}

PHP_METHOD(FinderOption, setBase)
{
	zval *path = NULL;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (path) {
		zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("base"), path);
	} else {
		zend_update_property_null(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("base"));
	}
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

PHP_METHOD(FinderOption, getReadMode)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "readMode", return_value);
}

PHP_METHOD(FinderOption, setReadMode)
{
	zend_object *mode = NULL;
	zval mode_zv;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS(mode, raidkon_fs_path_mode_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_OBJ(&mode_zv, mode);
	zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("readMode"), &mode_zv);
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

PHP_METHOD(FinderOption, setSkipDotDirs)
{
	zend_bool skip = 1;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(skip)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_bool(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("skipDotDirs"), skip);
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

PHP_METHOD(FinderOption, setFilterCallback)
{
	zval *callback = NULL;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("filter"), callback);
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

PHP_METHOD(FinderOption, hasFilterCallback)
{
	zval rv;
	zval *filter = raidkon_fs_option_read_prop(Z_OBJ_P(ZEND_THIS), "filter", &rv);

	RETURN_BOOL(filter && !Z_ISUNDEF_P(filter) && Z_TYPE_P(filter) != IS_NULL);
}

PHP_METHOD(FinderOption, clearFilterCallback)
{
	zend_update_property_null(raidkon_fs_finder_option_ce, Z_OBJ_P(ZEND_THIS), ZEND_STRL("filter"));
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

PHP_METHOD(FinderOption, getFilterCallback)
{
	raidkon_fs_option_return_prop(Z_OBJ_P(ZEND_THIS), "filter", return_value);
}

static const zend_function_entry raidkon_fs_finder_option_methods[] = {
	PHP_ME(FinderOption, __construct, arginfo_raidkon_fs_finder_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isMarkDirectories, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isSortResults, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isMatchLiteralWhenNoWildcards, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isNoBackslashEscape, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isOnlyDirectories, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isStopOnReadError, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isExpandBraces, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, getRoot, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, setRoot, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, getBase, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, setBase, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, getReadMode, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, setReadMode, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, isSkipDotDirs, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, setSkipDotDirs, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, setFilterCallback, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, hasFilterCallback, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, clearFilterCallback, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(FinderOption, getFilterCallback, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

static void raidkon_fs_options_declare_defaults(void)
{
	zend_declare_property_long(raidkon_fs_dir_option_ce, ZEND_STRL("permissions"), 0777, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_dir_option_ce, ZEND_STRL("recursive"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_dir_option_ce, ZEND_STRL("context"), ZEND_ACC_PUBLIC);

	zend_declare_property_bool(raidkon_fs_read_option_ce, ZEND_STRL("useIncludePath"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_read_option_ce, ZEND_STRL("context"), ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_fs_read_option_ce, ZEND_STRL("offset"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_read_option_ce, ZEND_STRL("length"), ZEND_ACC_PUBLIC);

	zend_declare_property_bool(raidkon_fs_open_option_ce, ZEND_STRL("useIncludePath"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_open_option_ce, ZEND_STRL("context"), ZEND_ACC_PUBLIC);

	zend_declare_property_bool(raidkon_fs_hash_option_ce, ZEND_STRL("binary"), 0, ZEND_ACC_PUBLIC);

	zend_declare_property_null(raidkon_fs_write_option_ce, ZEND_STRL("mode"), ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_write_option_ce, ZEND_STRL("conflict"), ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_write_option_ce, ZEND_STRL("createParents"), ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_write_option_ce, ZEND_STRL("atomic"), ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_write_option_ce, ZEND_STRL("lock"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_write_option_ce, ZEND_STRL("context"), ZEND_ACC_PUBLIC);

	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("markDirectories"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("sortResults"), 1, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("matchLiteralWhenNoWildcards"), 1, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("noBackslashEscape"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("onlyDirectories"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("stopOnReadError"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("expandBraces"), 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_finder_option_ce, ZEND_STRL("root"), ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_finder_option_ce, ZEND_STRL("base"), ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_finder_option_ce, ZEND_STRL("readMode"), ZEND_ACC_PUBLIC);
	zend_declare_property_bool(raidkon_fs_finder_option_ce, ZEND_STRL("skipDotDirs"), 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_fs_finder_option_ce, ZEND_STRL("filter"), ZEND_ACC_PUBLIC);
}

void raidkon_unified_spl_fs_options_minit(void)
{
	raidkon_fs_entities_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\EntitiesOption", raidkon_fs_entities_option_methods);
	zend_class_implements(raidkon_fs_entities_option_ce, 1, raidkon_fs_entities_option_interface_ce);

	raidkon_fs_iterator_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\IteratorOption", raidkon_fs_iterator_option_methods);
	zend_class_implements(raidkon_fs_iterator_option_ce, 1, raidkon_fs_iterator_option_interface_ce);

	raidkon_fs_write_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\WriteOption", raidkon_fs_write_option_methods);
	zend_class_implements(raidkon_fs_write_option_ce, 1, raidkon_fs_write_option_interface_ce);

	raidkon_fs_read_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\ReadOption", raidkon_fs_read_option_methods);
	zend_class_implements(raidkon_fs_read_option_ce, 1, raidkon_fs_read_option_interface_ce);

	raidkon_fs_open_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\OpenOption", raidkon_fs_open_option_methods);
	zend_class_implements(raidkon_fs_open_option_ce, 1, raidkon_fs_open_option_interface_ce);

	raidkon_fs_hash_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\HashOption", raidkon_fs_hash_option_methods);
	zend_class_implements(raidkon_fs_hash_option_ce, 1, raidkon_fs_hash_option_interface_ce);

	raidkon_fs_finder_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\FinderOption", raidkon_fs_finder_option_methods);
	zend_class_implements(raidkon_fs_finder_option_ce, 1, raidkon_fs_finder_option_interface_ce);

	raidkon_fs_dir_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\DirOption", raidkon_fs_dir_option_methods);
	zend_class_implements(raidkon_fs_dir_option_ce, 1, raidkon_fs_dir_option_interface_ce);

	raidkon_fs_options_declare_defaults();
}

void raidkon_unified_spl_fs_options_mshutdown(void)
{
}
