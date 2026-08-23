#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../spl/fs/fs.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_API.h"
#include "Zend/zend_interfaces.h"
#include "../../raidkon_php_compat.h"
#include <string.h>

zend_class_entry *raidkon_ufsr_fs_ce;

static zend_object_handlers raidkon_ufsr_fs_handlers;

static inline raidkon_ufsr_fs_object *raidkon_ufsr_fs_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_fs_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_fs_object, std));
}

static raidkon_ufsr_image_object *raidkon_ufsr_fs_image(raidkon_ufsr_fs_object *fs)
{
	return raidkon_ufsr_image_from_zval(&fs->image);
}

static zend_string *raidkon_ufsr_path_absolute(zend_string *path)
{
	zend_string *path_class;
	zend_class_entry *path_ce;
	zval path_zv, path_obj, abs;

	path_class = zend_string_init("raidkon\\unified\\fs\\Path", sizeof("raidkon\\unified\\fs\\Path") - 1, 0);
	path_ce = zend_lookup_class(path_class);
	zend_string_release(path_class);
	if (!path_ce) {
		return zend_string_copy(path);
	}
	ZVAL_STR(&path_zv, path);
	zend_call_known_function(
		zend_hash_str_find_ptr(&path_ce->function_table, "of", sizeof("of") - 1),
		NULL, path_ce, &path_obj, 1, &path_zv, NULL
	);
	if (Z_TYPE(path_obj) != IS_OBJECT) {
		return zend_string_copy(path);
	}
	zend_call_method_with_0_params(Z_OBJ(path_obj), Z_OBJCE(path_obj), NULL, "getAbsolute", &abs);
	zval_ptr_dtor(&path_obj);
	if (Z_TYPE(abs) != IS_STRING) {
		return zend_string_copy(path);
	}

	return zend_string_copy(Z_STR(abs));
}

static void raidkon_ufsr_fs_reload_layout(raidkon_ufsr_fs_object *fs)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);

	if (!img) {
		return;
	}
	raidkon_ufsr_superblock_read(img, &fs->superblock);
	raidkon_ufsr_clusters_free(&fs->clusters);
	raidkon_ufsr_clusters_from_image(img, &fs->superblock, &fs->clusters);
}

static void raidkon_ufsr_fs_free_obj(zend_object *obj)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(obj);

	zval_ptr_dtor(&fs->image);
	if (fs->mount_path) {
		zend_string_release(fs->mount_path);
		fs->mount_path = NULL;
	}
	raidkon_ufsr_clusters_free(&fs->clusters);
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_ufsr_fs_create_obj(zend_class_entry *ce)
{
	raidkon_ufsr_fs_object *fs;

	fs = ecalloc(1, sizeof(*fs));
	zend_object_std_init(&fs->std, ce);
	object_properties_init(&fs->std, ce);
	ZVAL_UNDEF(&fs->image);
	fs->mount_path = NULL;
	fs->index_trusted = 1;
	fs->allow_write = 0;
	fs->pack_session = NULL;
	memset(&fs->clusters, 0, sizeof(fs->clusters));
	fs->std.handlers = &raidkon_ufsr_fs_handlers;

	return &fs->std;
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_ufsr_fs_construct, 0, 0, 3)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, mountPath, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, allowWrite, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_fs_fromFile, 0, 1, raidkon\\unified\\fs\\provider\\ufsr\\UfsrFs, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, mount, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, allowWrite, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_getRootDir, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_isOwn, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_getContent, 0, 1, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_clearCache, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_fs, __construct)
{
	zval *image_zv;
	zend_string *mount;
	bool allow_write;
	raidkon_ufsr_fs_object *fs;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_STR(mount)
		Z_PARAM_BOOL(allow_write)
	ZEND_PARSE_PARAMETERS_END();

	fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	ZVAL_COPY(&fs->image, image_zv);
	fs->mount_path = zend_string_copy(mount);
	fs->allow_write = allow_write;
	img = raidkon_ufsr_fs_image(fs);
	if (!img) {
		zend_throw_exception(zend_ce_exception, "UFSR image missing", 0);
		RETURN_THROWS();
	}
	if (raidkon_ufsr_image_size(img) < RAIDKON_UFSR_SUPERBLOCK_SIZE) {
		if (!allow_write) {
			zend_throw_exception(zend_ce_exception, "UFSR image missing", 0);
			RETURN_THROWS();
		}
	} else {
		raidkon_ufsr_fs_reload_layout(fs);
	}
}

PHP_METHOD(raidkon_ufsr_fs, fromFile)
{
	zend_string *path, *mount = NULL;
	bool allow_write = 0;
	zval image_zv, mount_zv, allow_zv;

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(mount)
		Z_PARAM_BOOL(allow_write)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&image_zv, raidkon_ufsr_image_ce);
	ZVAL_BOOL(&allow_zv, allow_write);
	{
		zval path_zv;

		ZVAL_STR_COPY(&path_zv, path);
		zend_call_method_with_2_params(
			Z_OBJ(image_zv), raidkon_ufsr_image_ce, NULL, "__construct", NULL,
			&path_zv, &allow_zv
		);
		zval_ptr_dtor(&path_zv);
	}
	if (EG(exception)) {
		zval_ptr_dtor(&image_zv);
		RETURN_THROWS();
	}
	object_init_ex(return_value, raidkon_ufsr_fs_ce);
	if (!mount) {
		ZVAL_STRING(&mount_zv, RAIDKON_UFSR_PACK_MOUNT);
	} else {
		ZVAL_STR_COPY(&mount_zv, mount);
	}
	raidkon_zend_call_method_with_3_params(
		Z_OBJ_P(return_value), raidkon_ufsr_fs_ce, NULL, "__construct", NULL,
		&image_zv, &mount_zv, &allow_zv
	);
	zval_ptr_dtor(&mount_zv);
	zval_ptr_dtor(&image_zv);
}

PHP_METHOD(raidkon_ufsr_fs, getRootDir)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	RETURN_STR_COPY(fs->mount_path);
}

PHP_METHOD(raidkon_ufsr_fs, isOwn)
{
	zend_string *path;
	zend_string *canonical;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	canonical = raidkon_ufsr_path_absolute(path);
	if (zend_string_equals(canonical, fs->mount_path)) {
		zend_string_release(canonical);
		RETURN_TRUE;
	}
	{
		size_t mount_len = ZSTR_LEN(fs->mount_path);
		if (ZSTR_LEN(canonical) > mount_len + 1
			&& strncmp(ZSTR_VAL(canonical), ZSTR_VAL(fs->mount_path), mount_len) == 0
			&& ZSTR_VAL(canonical)[mount_len] == '/') {
			zend_string_release(canonical);
			RETURN_TRUE;
		}
	}
	zend_string_release(canonical);
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_fs, getContent)
{
	zend_string *path;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_image_object *img;
	zend_string *canonical, *internal;
	raidkon_ufsr_resolved_entry_t entry;
	zend_string *data;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_fs_image(fs);
	if (!img) {
		RETURN_NULL();
	}
	canonical = raidkon_ufsr_path_absolute(path);
	internal = raidkon_ufsr_internal_path_to_internal(fs->mount_path, canonical);
	zend_string_release(canonical);
	if (!internal) {
		RETURN_NULL();
	}
	if (!raidkon_ufsr_path_resolve(img, &fs->superblock, &fs->clusters, internal, &fs->index_trusted, fs->allow_write, &entry)) {
		zend_string_release(internal);
		RETURN_NULL();
	}
	if (entry.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		raidkon_ufsr_resolved_entry_free(&entry);
		zend_string_release(internal);
		RETURN_NULL();
	}
	data = raidkon_ufsr_payload_read(img, &fs->clusters, entry.content_offset, (int) entry.size);
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
	RETURN_STR(data);
}

PHP_METHOD(raidkon_ufsr_fs, clearCache)
{
}

static const zend_function_entry raidkon_ufsr_fs_methods[] = {
	ZEND_ME(raidkon_ufsr_fs, __construct, arginfo_raidkon_ufsr_fs_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, fromFile, arginfo_raidkon_ufsr_fs_fromFile, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_fs, getRootDir, arginfo_raidkon_ufsr_fs_getRootDir, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, isOwn, arginfo_raidkon_ufsr_fs_isOwn, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, getContent, arginfo_raidkon_ufsr_fs_getContent, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, clearCache, arginfo_raidkon_ufsr_fs_clearCache, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_fs_class(void)
{
	zend_class_entry ce;

	raidkon_ufsr_fs_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_fs_handlers.offset = XtOffsetOf(raidkon_ufsr_fs_object, std);
	raidkon_ufsr_fs_handlers.free_obj = raidkon_ufsr_fs_free_obj;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "UfsrFs", raidkon_ufsr_fs_methods);
	raidkon_ufsr_fs_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_fs_ce->create_object = raidkon_ufsr_fs_create_obj;
}

void raidkon_ufsr_attach_fs_interface(void)
{
	if (!raidkon_ufsr_fs_ce || !raidkon_fs_fs_interface_ce) {
		return;
	}

	zend_class_implements(raidkon_ufsr_fs_ce, 1, raidkon_fs_fs_interface_ce);
}
