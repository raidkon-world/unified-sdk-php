#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_stat_info_ce;

static void raidkon_fs_stat_info_set_long(zend_object *obj, const char *name, zend_long value)
{
	zval zv;

	ZVAL_LONG(&zv, value);
	zend_update_property(obj->ce, obj, name, strlen(name), &zv);
}

static zend_long raidkon_fs_stat_info_get_long(zend_object *obj, const char *name)
{
	zval rv;
	zval *prop = zend_read_property(obj->ce, obj, name, strlen(name), 0, &rv);

	if (!prop || Z_ISUNDEF_P(prop)) {
		return 0;
	}

	return zval_get_long(prop);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_stat_info_construct, 0, 0, 13)
	ZEND_ARG_TYPE_INFO(0, dev, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, ino, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, nlink, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, uid, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, gid, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, rdev, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, atime, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, mtime, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, ctime, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, blksize, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, blocks, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(StatInfo, __construct)
{
	zend_long dev, ino, mode, nlink, uid, gid, rdev, size, atime, mtime, ctime, blksize, blocks;
	zend_object *obj = Z_OBJ_P(ZEND_THIS);

	ZEND_PARSE_PARAMETERS_START(13, 13)
		Z_PARAM_LONG(dev)
		Z_PARAM_LONG(ino)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(nlink)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
		Z_PARAM_LONG(rdev)
		Z_PARAM_LONG(size)
		Z_PARAM_LONG(atime)
		Z_PARAM_LONG(mtime)
		Z_PARAM_LONG(ctime)
		Z_PARAM_LONG(blksize)
		Z_PARAM_LONG(blocks)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_fs_stat_info_set_long(obj, "dev", dev);
	raidkon_fs_stat_info_set_long(obj, "ino", ino);
	raidkon_fs_stat_info_set_long(obj, "mode", mode);
	raidkon_fs_stat_info_set_long(obj, "nlink", nlink);
	raidkon_fs_stat_info_set_long(obj, "uid", uid);
	raidkon_fs_stat_info_set_long(obj, "gid", gid);
	raidkon_fs_stat_info_set_long(obj, "rdev", rdev);
	raidkon_fs_stat_info_set_long(obj, "size", size);
	raidkon_fs_stat_info_set_long(obj, "atime", atime);
	raidkon_fs_stat_info_set_long(obj, "mtime", mtime);
	raidkon_fs_stat_info_set_long(obj, "ctime", ctime);
	raidkon_fs_stat_info_set_long(obj, "blksize", blksize);
	raidkon_fs_stat_info_set_long(obj, "blocks", blocks);
}

#define RAIDKON_FS_STAT_INFO_GETTER(method, prop) \
	PHP_METHOD(StatInfo, method) \
	{ \
		RETURN_LONG(raidkon_fs_stat_info_get_long(Z_OBJ_P(ZEND_THIS), prop)); \
	}

RAIDKON_FS_STAT_INFO_GETTER(getDev, "dev")
RAIDKON_FS_STAT_INFO_GETTER(getIno, "ino")
RAIDKON_FS_STAT_INFO_GETTER(getMode, "mode")
RAIDKON_FS_STAT_INFO_GETTER(getNlink, "nlink")
RAIDKON_FS_STAT_INFO_GETTER(getUid, "uid")
RAIDKON_FS_STAT_INFO_GETTER(getGid, "gid")
RAIDKON_FS_STAT_INFO_GETTER(getRdev, "rdev")
RAIDKON_FS_STAT_INFO_GETTER(getSize, "size")
RAIDKON_FS_STAT_INFO_GETTER(getAtime, "atime")
RAIDKON_FS_STAT_INFO_GETTER(getMtime, "mtime")
RAIDKON_FS_STAT_INFO_GETTER(getCtime, "ctime")
RAIDKON_FS_STAT_INFO_GETTER(getBlksize, "blksize")
RAIDKON_FS_STAT_INFO_GETTER(getBlocks, "blocks")

#undef RAIDKON_FS_STAT_INFO_GETTER

PHP_METHOD(StatInfo, perms)
{
	zend_long mode = raidkon_fs_stat_info_get_long(Z_OBJ_P(ZEND_THIS), "mode");

	RETURN_LONG(mode & 07777);
}

PHP_METHOD(StatInfo, pathType)
{
	zend_long mode = raidkon_fs_stat_info_get_long(Z_OBJ_P(ZEND_THIS), "mode");
	zend_ulong file_type = (zend_ulong) (mode & 0170000);
	const char *case_name = "Unknown";
	zend_object *case_obj;

	switch (file_type) {
		case 0040000:
			case_name = "Dir";
			break;
		case 0120000:
			case_name = "Link";
			break;
		case 0100000:
			case_name = "File";
			break;
		case 0010000:
			case_name = "Fifo";
			break;
		case 0020000:
			case_name = "Char";
			break;
		case 0060000:
			case_name = "Block";
			break;
		case 0140000:
			case_name = "Socket";
			break;
		default:
			break;
	}

	if (!raidkon_fs_path_type_ce) {
		RETURN_NULL();
	}

	case_obj = zend_enum_get_case_cstr(raidkon_fs_path_type_ce, case_name);
	if (!case_obj) {
		RETURN_NULL();
	}

	RETURN_OBJ_COPY(case_obj);
}

static const zend_function_entry raidkon_fs_stat_info_methods[] = {
	PHP_ME(StatInfo, __construct, arginfo_raidkon_fs_stat_info_construct, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getDev, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getIno, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getMode, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getNlink, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getUid, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getGid, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getRdev, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getSize, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getAtime, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getMtime, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getCtime, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getBlksize, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, getBlocks, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, perms, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(StatInfo, pathType, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

static void raidkon_fs_stat_info_declare_long_prop(zend_class_entry *ce, const char *name)
{
	zend_declare_property_long(ce, name, strlen(name), 0, ZEND_ACC_PUBLIC);
}

void raidkon_unified_spl_fs_stat_info_minit(void)
{
	raidkon_fs_stat_info_ce = raidkon_spl_fs_register_final_class(
		RAIDKON_FS_NS "\\StatInfo",
		raidkon_fs_stat_info_methods
	);
#if defined(ZEND_ACC_READONLY_CLASS)
	raidkon_fs_stat_info_ce->ce_flags |= ZEND_ACC_READONLY_CLASS;
#elif defined(ZEND_ACC_READONLY)
	raidkon_fs_stat_info_ce->ce_flags |= ZEND_ACC_READONLY;
#endif
	zend_class_implements(raidkon_fs_stat_info_ce, 1, raidkon_fs_stat_info_interface_ce);

	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "dev");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "ino");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "mode");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "nlink");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "uid");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "gid");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "rdev");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "size");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "atime");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "mtime");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "ctime");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "blksize");
	raidkon_fs_stat_info_declare_long_prop(raidkon_fs_stat_info_ce, "blocks");
}

void raidkon_unified_spl_fs_stat_info_mshutdown(void)
{
}
