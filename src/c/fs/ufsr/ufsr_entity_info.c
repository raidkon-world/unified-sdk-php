#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../spl/fs/fs.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_enum.h"

ZEND_BEGIN_ARG_INFO_EX(arginfo_ufsr_entity_none, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_entity_bool, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_ufsr_entity_mixed, 0, 0, -1)
	ZEND_ARG_VARIADIC_INFO(0, arguments)
ZEND_END_ARG_INFO()

zend_class_entry *raidkon_ufsr_entity_info_ce;

static zend_object_handlers raidkon_ufsr_entity_info_handlers;

typedef struct {
	zval path;
	zval entry;
	zend_string *symlink_target;
	bool writable;
	zend_object std;
} raidkon_ufsr_entity_info_object;

static inline raidkon_ufsr_entity_info_object *raidkon_ufsr_entity_info_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_entity_info_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_entity_info_object, std));
}

static void raidkon_ufsr_entity_info_free_obj(zend_object *obj)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(obj);

	zval_ptr_dtor(&info->path);
	zval_ptr_dtor(&info->entry);
	if (info->symlink_target) {
		zend_string_release(info->symlink_target);
	}
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_ufsr_entity_info_create_obj(zend_class_entry *ce)
{
	raidkon_ufsr_entity_info_object *info;

	info = ecalloc(1, sizeof(*info));
	zend_object_std_init(&info->std, ce);
	object_properties_init(&info->std, ce);
	ZVAL_UNDEF(&info->path);
	ZVAL_UNDEF(&info->entry);
	info->std.handlers = &raidkon_ufsr_entity_info_handlers;

	return &info->std;
}

PHP_METHOD(raidkon_ufsr_entity_info, __construct)
{
	zval *path_zv, *entry_zv;
	zend_string *symlink_target = NULL;
	bool writable = 0;
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(3, 4)
		Z_PARAM_ZVAL(path_zv)
		Z_PARAM_ZVAL(entry_zv)
		Z_PARAM_STR_OR_NULL(symlink_target)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(writable)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&info->path, path_zv);
	ZVAL_COPY(&info->entry, entry_zv);
	info->writable = writable;
	if (symlink_target) {
		info->symlink_target = zend_string_copy(symlink_target);
	}
}

static bool raidkon_ufsr_entity_info_read_entry_long(raidkon_ufsr_entity_info_object *info, const char *prop, zend_long *out)
{
	zval rv;
	zval *zv;

	if (Z_TYPE(info->entry) != IS_OBJECT) {
		return 0;
	}
	zv = zend_read_property(Z_OBJCE_P(&info->entry), Z_OBJ_P(&info->entry), prop, strlen(prop), 1, &rv);
	if (!zv || Z_TYPE_P(zv) == IS_UNDEF) {
		return 0;
	}
	if (Z_TYPE_P(zv) != IS_LONG) {
		return 0;
	}
	*out = Z_LVAL_P(zv);

	return 1;
}

static bool raidkon_ufsr_entity_info_entry_is_dir(raidkon_ufsr_entity_info_object *info)
{
	zend_long type;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "type", &type)) {
		return 0;
	}

	return type == RAIDKON_UFSR_CHILD_TYPE_DIR;
}

static bool raidkon_ufsr_entity_info_entry_is_symlink(raidkon_ufsr_entity_info_object *info)
{
	zend_long type;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "type", &type)) {
		return 0;
	}

	return type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK;
}

static zend_object *raidkon_ufsr_entity_info_path_type_case(const char *case_name)
{
	if (!raidkon_fs_path_type_ce) {
		return NULL;
	}

	return zend_enum_get_case_cstr(raidkon_fs_path_type_ce, case_name);
}

static zval *raidkon_ufsr_entity_info_build_stat(raidkon_ufsr_entity_info_object *info, zval *out)
{
	zend_long mode, uid, gid, size, atime, mtime, ctime, child_offset;
	zend_function *ctor;
	zval argv[13];
	uint32_t i;

	if (!raidkon_fs_stat_info_ce
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "mode", &mode)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "uid", &uid)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "gid", &gid)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "size", &size)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "atime", &atime)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "mtime", &mtime)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "ctime", &ctime)
		|| !raidkon_ufsr_entity_info_read_entry_long(info, "childOffset", &child_offset)) {
		ZVAL_NULL(out);

		return out;
	}
	if (raidkon_ufsr_entity_info_entry_is_dir(info)) {
		mode |= 040000;
	} else if (raidkon_ufsr_entity_info_entry_is_symlink(info)) {
		mode |= 0120000;
	} else {
		mode |= 0100000;
	}
	ctor = zend_hash_str_find_ptr(&raidkon_fs_stat_info_ce->function_table, ZEND_CONSTRUCTOR_FUNC_NAME, strlen(ZEND_CONSTRUCTOR_FUNC_NAME));
	if (!ctor) {
		ZVAL_NULL(out);

		return out;
	}
	ZVAL_LONG(&argv[0], 0);
	ZVAL_LONG(&argv[1], child_offset);
	ZVAL_LONG(&argv[2], mode);
	ZVAL_LONG(&argv[3], 1);
	ZVAL_LONG(&argv[4], uid);
	ZVAL_LONG(&argv[5], gid);
	ZVAL_LONG(&argv[6], 0);
	ZVAL_LONG(&argv[7], size);
	ZVAL_LONG(&argv[8], atime);
	ZVAL_LONG(&argv[9], mtime);
	ZVAL_LONG(&argv[10], ctime);
	ZVAL_LONG(&argv[11], 4096);
	ZVAL_LONG(&argv[12], (size + 511) / 512);
	object_init_ex(out, raidkon_fs_stat_info_ce);
	zend_call_known_function(ctor, Z_OBJ_P(out), raidkon_fs_stat_info_ce, NULL, 13, argv, NULL);
	for (i = 0; i < 13; i++) {
		zval_ptr_dtor(&argv[i]);
	}
	if (EG(exception)) {
		zval_ptr_dtor(out);
		ZVAL_NULL(out);
	}

	return out;
}

PHP_METHOD(raidkon_ufsr_entity_info, getPath)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));

	RETURN_ZVAL(&info->path, 1, 0);
}

PHP_METHOD(raidkon_ufsr_entity_info, exists)
{
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_entity_info, isFile)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long type;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "type", &type)) {
		RETURN_FALSE;
	}
	RETURN_BOOL(type == RAIDKON_UFSR_CHILD_TYPE_FILE);
}

PHP_METHOD(raidkon_ufsr_entity_info, isDir)
{
	RETURN_BOOL(raidkon_ufsr_entity_info_entry_is_dir(raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()))));
}

PHP_METHOD(raidkon_ufsr_entity_info, isLink)
{
	RETURN_BOOL(raidkon_ufsr_entity_info_entry_is_symlink(raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()))));
}

PHP_METHOD(raidkon_ufsr_entity_info, isReadable)
{
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_entity_info, isWritable)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(info->writable);
}

PHP_METHOD(raidkon_ufsr_entity_info, isExecutable)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long mode;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "mode", &mode)) {
		RETURN_FALSE;
	}
	RETURN_BOOL((mode & 0111) != 0);
}

PHP_METHOD(raidkon_ufsr_entity_info, getSize)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long size;

	if (raidkon_ufsr_entity_info_entry_is_dir(info)) {
		RETURN_LONG(0);
	}
	if (!raidkon_ufsr_entity_info_read_entry_long(info, "size", &size)) {
		RETURN_NULL();
	}
	RETURN_LONG(size);
}

PHP_METHOD(raidkon_ufsr_entity_info, getType)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_object *case_obj = NULL;
	zend_long type;

	if (raidkon_ufsr_entity_info_entry_is_symlink(info)) {
		case_obj = raidkon_ufsr_entity_info_path_type_case("Link");
	} else if (raidkon_ufsr_entity_info_entry_is_dir(info)) {
		case_obj = raidkon_ufsr_entity_info_path_type_case("Dir");
	} else if (raidkon_ufsr_entity_info_read_entry_long(info, "type", &type) && type == RAIDKON_UFSR_CHILD_TYPE_FILE) {
		case_obj = raidkon_ufsr_entity_info_path_type_case("File");
	} else {
		case_obj = raidkon_ufsr_entity_info_path_type_case("Unknown");
	}
	if (case_obj) {
		RETURN_OBJ_COPY(case_obj);
	}
	RETURN_NULL();
}

PHP_METHOD(raidkon_ufsr_entity_info, getMimeContentType)
{
	RETURN_NULL();
}

PHP_METHOD(raidkon_ufsr_entity_info, getModificationTime)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long mtime;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "mtime", &mtime)) {
		RETURN_NULL();
	}
	RETURN_LONG(mtime);
}

PHP_METHOD(raidkon_ufsr_entity_info, getAccessTime)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long atime;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "atime", &atime)) {
		RETURN_NULL();
	}
	RETURN_LONG(atime);
}

PHP_METHOD(raidkon_ufsr_entity_info, getMetadataChangeTime)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long ctime;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "ctime", &ctime)) {
		RETURN_NULL();
	}
	RETURN_LONG(ctime);
}

PHP_METHOD(raidkon_ufsr_entity_info, getPerms)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long mode;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "mode", &mode)) {
		RETURN_NULL();
	}
	RETURN_LONG(mode & 07777);
}

PHP_METHOD(raidkon_ufsr_entity_info, getOwner)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long uid;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "uid", &uid)) {
		RETURN_NULL();
	}
	RETURN_LONG(uid);
}

PHP_METHOD(raidkon_ufsr_entity_info, getGroup)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long gid;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "gid", &gid)) {
		RETURN_NULL();
	}
	RETURN_LONG(gid);
}

PHP_METHOD(raidkon_ufsr_entity_info, getInode)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long child_offset;

	if (!raidkon_ufsr_entity_info_read_entry_long(info, "childOffset", &child_offset)) {
		RETURN_NULL();
	}
	RETURN_LONG(child_offset);
}

PHP_METHOD(raidkon_ufsr_entity_info, getLinkTarget)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));

	if (!raidkon_ufsr_entity_info_entry_is_symlink(info) || !info->symlink_target) {
		RETURN_NULL();
	}
	RETURN_STR_COPY(info->symlink_target);
}

PHP_METHOD(raidkon_ufsr_entity_info, getLinkInfo)
{
	raidkon_ufsr_entity_info_object *info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis()));
	zend_long size;

	if (!raidkon_ufsr_entity_info_entry_is_symlink(info)) {
		RETURN_NULL();
	}
	if (!raidkon_ufsr_entity_info_read_entry_long(info, "size", &size)) {
		RETURN_NULL();
	}
	RETURN_LONG(size);
}

PHP_METHOD(raidkon_ufsr_entity_info, getStat)
{
	raidkon_ufsr_entity_info_build_stat(raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis())), return_value);
}

PHP_METHOD(raidkon_ufsr_entity_info, getLstat)
{
	raidkon_ufsr_entity_info_build_stat(raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(getThis())), return_value);
}

zval *raidkon_ufsr_entity_info_create_zval(zval *path_zv, zval *entry_zv, zend_string *symlink_target, bool writable, zval *out)
{
	raidkon_ufsr_entity_info_object *info;

	object_init_ex(out, raidkon_ufsr_entity_info_ce);
	info = raidkon_ufsr_entity_info_from_obj(Z_OBJ_P(out));
	ZVAL_COPY(&info->path, path_zv);
	ZVAL_COPY(&info->entry, entry_zv);
	info->writable = writable;
	if (symlink_target) {
		info->symlink_target = zend_string_copy(symlink_target);
	}

	return out;
}

static const zend_function_entry raidkon_ufsr_entity_info_methods[] = {
	ZEND_ME(raidkon_ufsr_entity_info, __construct, arginfo_ufsr_entity_none, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getPath, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, exists, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, isFile, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, isDir, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, isLink, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, isReadable, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, isWritable, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, isExecutable, arginfo_ufsr_entity_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getSize, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getType, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getMimeContentType, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getModificationTime, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getAccessTime, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getMetadataChangeTime, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getPerms, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getOwner, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getGroup, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getInode, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getLinkTarget, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getLinkInfo, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getStat, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_entity_info, getLstat, arginfo_ufsr_entity_mixed, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_entity_info_class(void)
{
	zend_class_entry ce;

	raidkon_ufsr_entity_info_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_entity_info_handlers.offset = XtOffsetOf(raidkon_ufsr_entity_info_object, std);
	raidkon_ufsr_entity_info_handlers.free_obj = raidkon_ufsr_entity_info_free_obj;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "EntityInfo", raidkon_ufsr_entity_info_methods);
	raidkon_ufsr_entity_info_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_entity_info_ce->create_object = raidkon_ufsr_entity_info_create_obj;
	if (raidkon_fs_entity_info_interface_ce) {
		zend_class_implements(raidkon_ufsr_entity_info_ce, 1, raidkon_fs_entity_info_interface_ce);
	}
}
