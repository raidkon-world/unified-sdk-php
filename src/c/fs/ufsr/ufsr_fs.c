#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "ufsr_bindings_helpers.h"
#include "../api.h"
#include "../../spl/fs/fs.h"
#include "../../spl/fs/common.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_API.h"
#include "Zend/zend_interfaces.h"
#include "../../raidkon_php_compat.h"
#include "ext/hash/php_hash.h"
#include <dlfcn.h>
#include <string.h>

zend_class_entry *raidkon_ufsr_fs_ce;

static zend_object_handlers raidkon_ufsr_fs_handlers;

static inline raidkon_ufsr_fs_object *raidkon_ufsr_fs_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_fs_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_fs_object, std));
}

raidkon_ufsr_fs_object *raidkon_ufsr_fs_from_zobj(zend_object *obj)
{
	return raidkon_ufsr_fs_from_obj(obj);
}

static raidkon_ufsr_image_object *raidkon_ufsr_fs_image(raidkon_ufsr_fs_object *fs)
{
	return raidkon_ufsr_image_from_zval(&fs->image);
}

static inline raidkon_ufsr_pack_session_object *raidkon_ufsr_fs_pack_session(raidkon_ufsr_fs_object *fs)
{
	if (Z_TYPE(fs->pack_session_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE(fs->pack_session_zv), raidkon_ufsr_pack_session_ce)) {
		return NULL;
	}

	return (raidkon_ufsr_pack_session_object *) (
		(char *) Z_OBJ(fs->pack_session_zv) - XtOffsetOf(raidkon_ufsr_pack_session_object, std)
	);
}

static void raidkon_ufsr_fs_staging_begin(raidkon_ufsr_fs_object *fs)
{
	raidkon_ufsr_pack_session_object *session = raidkon_ufsr_fs_pack_session(fs);

	if (!session) {
		ZVAL_UNDEF(&fs->pack_session_zv);
		object_init_ex(&fs->pack_session_zv, raidkon_ufsr_pack_session_ce);
		session = raidkon_ufsr_fs_pack_session(fs);
	}
	if (!session) {
		return;
	}
	session->active = 1;
	zend_hash_clean(&session->staged);
	fs->pack_active = 1;
}

static void raidkon_ufsr_fs_pack_session_close(raidkon_ufsr_pack_session_object *session)
{
	if (!session) {
		return;
	}
	session->active = 0;
	zend_hash_clean(&session->staged);
}

static void raidkon_ufsr_fs_staging_end(raidkon_ufsr_fs_object *fs)
{
	raidkon_ufsr_pack_session_object *session = raidkon_ufsr_fs_pack_session(fs);

	if (session) {
		raidkon_ufsr_fs_pack_session_close(session);
	}
	if (Z_TYPE(fs->pack_session_zv) != IS_UNDEF) {
		zval_ptr_dtor(&fs->pack_session_zv);
		ZVAL_UNDEF(&fs->pack_session_zv);
	}
	fs->pack_active = 0;
	fs->pack_session = NULL;
}

static void raidkon_ufsr_fs_detach_pack_session(raidkon_ufsr_fs_object *fs)
{
	if (!fs->pack_session) {
		return;
	}
	raidkon_ufsr_pack_session_release(fs->pack_session);
	fs->pack_session = NULL;
	fs->pack_session_obj = NULL;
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

static void raidkon_ufsr_fs_maybe_refresh_size(raidkon_ufsr_fs_object *fs)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);
	int size;

	if (!img) {
		return;
	}
	size = raidkon_ufsr_image_refresh_size(img);
	if ((uint64_t) size != fs->superblock.size) {
		fs->superblock.size = (uint64_t) size;
	}
}

static zend_object **raidkon_ufsr_fs_live = NULL;
static size_t raidkon_ufsr_fs_live_count = 0;

static void raidkon_ufsr_fs_track_live(zend_object *obj)
{
	if (!obj) {
		return;
	}

	GC_ADDREF(obj);
	raidkon_ufsr_fs_live = erealloc(
		raidkon_ufsr_fs_live,
		(raidkon_ufsr_fs_live_count + 1) * sizeof(zend_object *)
	);
	raidkon_ufsr_fs_live[raidkon_ufsr_fs_live_count++] = obj;
}

static void raidkon_ufsr_fs_untrack_live(zend_object *obj)
{
	size_t write = 0;

	if (!obj || !raidkon_ufsr_fs_live || raidkon_ufsr_fs_live_count == 0) {
		return;
	}

	for (size_t i = 0; i < raidkon_ufsr_fs_live_count; i++) {
		if (raidkon_ufsr_fs_live[i] == obj) {
			continue;
		}
		if (write != i) {
			raidkon_ufsr_fs_live[write] = raidkon_ufsr_fs_live[i];
		}
		write++;
	}
	raidkon_ufsr_fs_live_count = write;
}

static void raidkon_ufsr_fs_recover_object(raidkon_ufsr_fs_object *fs)
{
	raidkon_ufsr_image_object *img;

	if (!fs) {
		return;
	}

	if (fs->pack_active) {
		raidkon_ufsr_fs_staging_end(fs);
	}
	fs->index_trusted = 0;
	img = raidkon_ufsr_fs_image(fs);
	if (img) {
		raidkon_ufsr_image_ensure_open(img);
	}
	raidkon_ufsr_fs_reload_layout(fs);
	raidkon_ufsr_fs_maybe_refresh_size(fs);
}

void raidkon_ufsr_recover_all_after_embed_proc_epoch_impl(void)
{
	for (size_t i = 0; i < raidkon_ufsr_fs_live_count; i++) {
		zend_object *obj = raidkon_ufsr_fs_live[i];

		if (!obj) {
			continue;
		}
		raidkon_ufsr_fs_recover_object(raidkon_ufsr_fs_from_obj(obj));
	}
}

void raidkon_ufsr_recover_all_after_embed_proc_epoch(void)
{
	typedef int (*eval_active_fn)(void);
	typedef void (*defer_request_fn)(void);
	static eval_active_fn eval_active = NULL;
	static defer_request_fn defer_request = NULL;
	static int resolved = 0;

	if (!resolved) {
		eval_active = (eval_active_fn) dlsym(RTLD_DEFAULT, "php_bridge_eval_is_active");
		defer_request = (defer_request_fn) dlsym(RTLD_DEFAULT, "raidkon_exec_request_ufsr_recover_after_embed_proc_epoch");
		resolved = 1;
	}

	if (eval_active && eval_active() && defer_request) {
		defer_request();
		return;
	}

	raidkon_ufsr_recover_all_after_embed_proc_epoch_impl();
}

void raidkon_ufsr_fs_live_mshutdown(void)
{
	zend_object **objs = raidkon_ufsr_fs_live;
	size_t count = raidkon_ufsr_fs_live_count;

	raidkon_ufsr_fs_live = NULL;
	raidkon_ufsr_fs_live_count = 0;

	if (!objs || count == 0) {
		return;
	}

	for (size_t i = 0; i < count; i++) {
		if (objs[i]) {
			OBJ_RELEASE(objs[i]);
		}
	}
	efree(objs);
}

static zend_string *raidkon_ufsr_path_absolute(zend_string *path)
{
	zend_string *norm = raidkon_fs_normalize_mount_path(path);
	zend_string *abs = raidkon_fs_resolve_mount_path(norm);

	zend_string_release(norm);

	return abs;
}

zend_string *raidkon_ufsr_fs_to_internal(raidkon_ufsr_fs_object *fs, zend_string *path)
{
	zend_string *canonical = raidkon_ufsr_path_absolute(path);
	zend_string *internal = raidkon_ufsr_internal_path_to_internal(fs->mount_path, canonical);

	zend_string_release(canonical);

	return internal;
}

static void raidkon_ufsr_fs_after_mutation(raidkon_ufsr_fs_object *fs);

static bool raidkon_ufsr_fs_is_own_path(raidkon_ufsr_fs_object *fs, zend_string *path);

static void raidkon_ufsr_fs_throw_not_found(void)
{
	zend_string *class_name = zend_string_init(
		"raidkon\\unified\\exceptions\\fs\\NotFoundException",
		sizeof("raidkon\\unified\\exceptions\\fs\\NotFoundException") - 1, 0
	);
	zend_class_entry *ce = zend_lookup_class(class_name);

	zend_string_release(class_name);
	if (ce) {
		zend_throw_exception(ce, "", 0);
	} else {
		zend_throw_exception(zend_ce_exception, "Not found", 0);
	}
}

static void raidkon_ufsr_fs_assert_own_path(raidkon_ufsr_fs_object *fs, zend_string *path)
{
	if (!raidkon_ufsr_fs_is_own_path(fs, path)) {
		raidkon_ufsr_fs_throw_not_found();
		zend_bailout();
	}
}

static void raidkon_ufsr_fs_read_dir_option(zval *option, int *permissions, bool *want_recursive)
{
	zval perm_zv, rec_zv;

	*permissions = 0755;
	*want_recursive = 0;
	if (!option || Z_TYPE_P(option) != IS_OBJECT) {
		return;
	}
	zend_call_method_with_0_params(Z_OBJ_P(option), Z_OBJCE_P(option), NULL, "getPermissions", &perm_zv);
	if (Z_TYPE(perm_zv) == IS_LONG) {
		*permissions = (int) Z_LVAL(perm_zv) & 07777;
	}
	zval_ptr_dtor(&perm_zv);
	zend_call_method_with_0_params(Z_OBJ_P(option), Z_OBJCE_P(option), NULL, "isRecursive", &rec_zv);
	*want_recursive = zend_is_true(&rec_zv);
	zval_ptr_dtor(&rec_zv);
}

static bool raidkon_ufsr_fs_mutate_attr(
	raidkon_ufsr_fs_object *fs,
	zend_string *path,
	int mode,
	int uid,
	int gid,
	int mtime,
	int atime
)
{
	zend_string *internal;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_resolved_entry_t entry;

	if (!fs->allow_write) {
		return 0;
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		return 0;
	}
	if (!raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		zend_string_release(internal);

		return 0;
	}
	img = raidkon_ufsr_fs_image(fs);
	if (!img || !raidkon_ufsr_mutator_mutate_metadata(img, &fs->superblock, &fs->clusters, &entry, mode, uid, gid, mtime, atime)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		zend_string_release(internal);

		return 0;
	}
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
	raidkon_ufsr_fs_after_mutation(fs);

	return 1;
}

struct raidkon_ufsr_entities_ctx {
	raidkon_ufsr_fs_object *fs;
	zend_string *internal;
	zval *paths;
};

static void raidkon_ufsr_entities_child_consumer(raidkon_ufsr_child_record_t *child, void *raw_ctx)
{
	struct raidkon_ufsr_entities_ctx *ctx = (struct raidkon_ufsr_entities_ctx *) raw_ctx;
	zend_string *child_internal = raidkon_ufsr_internal_path_join(ctx->internal, child->name);
	zend_string *path = raidkon_ufsr_internal_path_from_internal(ctx->fs->mount_path, child_internal);

	add_next_index_str(ctx->paths, path);
	zend_string_release(child_internal);
}

PHP_METHOD(raidkon_ufsr_fs, entities)
{
	zend_string *path;
	zval *option = NULL;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_image_object *img;
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	zval paths, iter_ret;
	zend_class_entry *iter_ce;
	struct raidkon_ufsr_entities_ctx ctx;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(option, raidkon_fs_read_option_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	(void) option;

	raidkon_ufsr_fs_assert_own_path(fs, path);
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		iter_ce = raidkon_fs_list_iterator_ce;
		if (!iter_ce) {
			RETURN_THROWS();
		}
		array_init(&paths);
		object_init_ex(return_value, iter_ce);
		zend_call_method_with_1_params(Z_OBJ_P(return_value), iter_ce, NULL, "__construct", NULL, &paths);
		zval_ptr_dtor(&paths);

		return;
	}
	img = raidkon_ufsr_fs_image(fs);
	array_init(&paths);
	if (raidkon_ufsr_fs_resolve(fs, internal, &entry) && entry.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		ctx.fs = fs;
		ctx.internal = internal;
		ctx.paths = &paths;
		raidkon_ufsr_directory_each_child(img, &fs->clusters, entry.content_offset, raidkon_ufsr_entities_child_consumer, &ctx);
		raidkon_ufsr_resolved_entry_free(&entry);
	} else if (raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		raidkon_ufsr_resolved_entry_free(&entry);
	}
	zend_string_release(internal);
	iter_ce = raidkon_fs_list_iterator_ce;
	if (!iter_ce) {
		zval_ptr_dtor(&paths);
		RETURN_THROWS();
	}
	object_init_ex(return_value, iter_ce);
	zend_call_method_with_1_params(Z_OBJ_P(return_value), iter_ce, NULL, "__construct", &iter_ret, &paths);
	zval_ptr_dtor(&paths);
}

PHP_METHOD(raidkon_ufsr_fs, setChmod)
{
	zend_string *path;
	zend_long permissions;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(permissions)
	ZEND_PARSE_PARAMETERS_END();

	// Read-only образ: операция недоступна, и контракт возвращает null,
	// а не false — false означал бы «попробовали и не вышло».
	if (!fs->allow_write) {
		RETURN_NULL();
	}
	if (!raidkon_ufsr_fs_mutate_attr(fs, path, (int) permissions & 07777, -1, -1, -1, -1)) {
		RETURN_FALSE;
	}
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, setChown)
{
	zend_string *path;
	zval *user_zv;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		// Принимаем любой тип: нечисловое имя пользователя — не ошибка
		// вызова, а отказ операции. С Z_PARAM_LONG PHP бросал TypeError на
		// setChown($path, 'root'), а вызывающий ждёт false.
		Z_PARAM_ZVAL(user_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	if (!user_zv || Z_TYPE_P(user_zv) != IS_LONG) {
		RETURN_FALSE;
	}
	if (!raidkon_ufsr_fs_mutate_attr(fs, path, -1, (int) Z_LVAL_P(user_zv), -1, -1, -1)) {
		RETURN_FALSE;
	}
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, setChgrp)
{
	zend_string *path;
	zval *group_zv;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		// Как и setChown: нечисловая группа — отказ операции (false), а не
		// TypeError.
		Z_PARAM_ZVAL(group_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	if (!group_zv || Z_TYPE_P(group_zv) != IS_LONG) {
		RETURN_FALSE;
	}
	if (!raidkon_ufsr_fs_mutate_attr(fs, path, -1, -1, (int) Z_LVAL_P(group_zv), -1, -1)) {
		RETURN_FALSE;
	}
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, touch)
{
	zend_string *path;
	zend_long mtime = -1, atime = -1;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	raidkon_ufsr_image_object *img;
	zend_long mtime_ns, atime_ns;

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(mtime)
		Z_PARAM_LONG(atime)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		RETURN_NULL();
	}
	mtime_ns = mtime >= 0 ? mtime : (zend_long) time(NULL);
	atime_ns = atime >= 0 ? atime : (mtime >= 0 ? mtime : (zend_long) time(NULL));
	if (!raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		img = raidkon_ufsr_fs_image(fs);
		// ensure_directory здесь вызывать нельзя: он создаёт КАТАЛОГ с именем
		// файла, и следующий put_content_internal писал бы в каталог —
		// возвращал -1, и touch на новом файле отдавал false. Файл создаёт
		// сам put_content_internal (ветка create_entry).
		(void) img;
		if (raidkon_ufsr_fs_put_content_internal(fs, internal, "", 0) < 0) {
			zend_string_release(internal);
			RETURN_FALSE;
		}
		zend_string_release(internal);
		if (!raidkon_ufsr_fs_mutate_attr(fs, path, -1, -1, -1, (int) mtime_ns, (int) atime_ns)) {
			RETURN_FALSE;
		}
		RETURN_TRUE;
	}
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
	if (!raidkon_ufsr_fs_mutate_attr(fs, path, -1, -1, -1, (int) mtime_ns, (int) atime_ns)) {
		RETURN_FALSE;
	}
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, unlink)
{
	zend_string *path;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal || !raidkon_ufsr_fs_resolve(fs, internal, &entry) || entry.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		if (internal) {
			raidkon_ufsr_resolved_entry_free(&entry);
			zend_string_release(internal);
		}
		RETURN_NULL();
	}
	img = raidkon_ufsr_fs_image(fs);
	if (!raidkon_ufsr_mutator_delete_entry(img, &fs->superblock, &fs->clusters, internal, &entry)) {
		if (EG(exception)) {
			zend_clear_exception();
		}
		raidkon_ufsr_resolved_entry_free(&entry);
		zend_string_release(internal);
		RETURN_FALSE;
	}
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
	raidkon_ufsr_fs_after_mutation(fs);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, mkdir)
{
	zend_string *path;
	zval *option = NULL;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	int permissions;
	bool recursive;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_resolved_entry_t entry;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		RETURN_NULL();
	}
	raidkon_ufsr_fs_read_dir_option(option, &permissions, &recursive);
	img = raidkon_ufsr_fs_image(fs);
	if (!raidkon_ufsr_mutator_ensure_directory(img, &fs->superblock, &fs->clusters, internal, permissions, 0, 0, recursive)) {
		zend_string_release(internal);
		RETURN_FALSE;
	}
	raidkon_ufsr_fs_after_mutation(fs);
	if (!raidkon_ufsr_fs_resolve(fs, internal, &entry) || entry.type != RAIDKON_UFSR_CHILD_TYPE_DIR) {
		if (internal) {
			raidkon_ufsr_resolved_entry_free(&entry);
		}
		zend_string_release(internal);
		RETURN_FALSE;
	}
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, rmdir)
{
	zend_string *path;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal || ZSTR_LEN(internal) == 0 || !raidkon_ufsr_fs_resolve(fs, internal, &entry) || entry.type != RAIDKON_UFSR_CHILD_TYPE_DIR) {
		if (internal) {
			raidkon_ufsr_resolved_entry_free(&entry);
			zend_string_release(internal);
		}
		RETURN_NULL();
	}
	img = raidkon_ufsr_fs_image(fs);
	if (!raidkon_ufsr_mutator_delete_entry(img, &fs->superblock, &fs->clusters, internal, &entry)) {
		// Непустой каталог — не исключение для вызывающего, а отказ:
		// контракт rmdir возвращает false. Мутатор бросает ENOTEMPTY как
		// RuntimeException, поэтому исключение снимаем здесь.
		if (EG(exception)) {
			zend_clear_exception();
		}
		raidkon_ufsr_resolved_entry_free(&entry);
		zend_string_release(internal);
		RETURN_FALSE;
	}
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
	raidkon_ufsr_fs_after_mutation(fs);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, symlinkTo)
{
	zend_string *path, *target;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	raidkon_ufsr_image_object *img;
	zend_string *payload;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(target)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	if (ZSTR_LEN(target) == 0) {
		RETURN_FALSE;
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		RETURN_NULL();
	}
	if (raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		zend_string_release(internal);
		RETURN_FALSE;
	}
	img = raidkon_ufsr_fs_image(fs);
	{
		zend_string *parent = raidkon_ufsr_internal_path_dirname(internal);

		if (ZSTR_LEN(parent) > 0 && !raidkon_ufsr_fs_resolve(fs, parent, &entry)) {
			if (!raidkon_ufsr_mutator_ensure_directory(img, &fs->superblock, &fs->clusters, parent, 0755, 0, 0, 1)) {
				zend_string_release(parent);
				zend_string_release(internal);
				RETURN_FALSE;
			}
		} else if (ZSTR_LEN(parent) > 0) {
			raidkon_ufsr_resolved_entry_free(&entry);
		}
		zend_string_release(parent);
	}
	payload = zend_string_copy(target);
	if (!raidkon_ufsr_mutator_create_entry_exported(
		img, &fs->superblock, &fs->clusters, internal,
		RAIDKON_UFSR_CHILD_TYPE_SYMLINK, 0777, 0, 0, payload
	)) {
		zend_string_release(payload);
		zend_string_release(internal);
		RETURN_FALSE;
	}
	zend_string_release(payload);
	zend_string_release(internal);
	raidkon_ufsr_fs_after_mutation(fs);
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_fs, linkTo)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_fs, copyTo)
{
	zend_string *path, *destination;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *src_internal, *dst_internal;
	raidkon_ufsr_resolved_entry_t src;
	raidkon_ufsr_image_object *img;
	zval copy_arg, copy_ret, content_arg;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(destination)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	src_internal = raidkon_ufsr_fs_to_internal(fs, path);
	dst_internal = raidkon_ufsr_fs_to_internal(fs, destination);
	if (!src_internal || !dst_internal || !raidkon_ufsr_fs_resolve(fs, src_internal, &src)) {
		if (src_internal) {
			zend_string_release(src_internal);
		}
		if (dst_internal) {
			zend_string_release(dst_internal);
		}
		RETURN_NULL();
	}
	if (src.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		zval dir_opt, perm_zv, rec_zv;

		object_init_ex(&dir_opt, raidkon_fs_dir_option_ce);
		ZVAL_LONG(&perm_zv, 0755);
		ZVAL_FALSE(&rec_zv);
		zend_call_method_with_2_params(Z_OBJ(dir_opt), raidkon_fs_dir_option_ce, NULL, "__construct", NULL, &perm_zv, &rec_zv);
		zval_ptr_dtor(&perm_zv);
		zval_ptr_dtor(&rec_zv);
		ZVAL_STR_COPY(&copy_arg, destination);
		zend_call_method_with_2_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "mkdir", &copy_ret, &copy_arg, &dir_opt);
		zval_ptr_dtor(&copy_arg);
		zval_ptr_dtor(&dir_opt);
		raidkon_ufsr_resolved_entry_free(&src);
		zend_string_release(src_internal);
		zend_string_release(dst_internal);
		RETURN_ZVAL(&copy_ret, 0, 1);
	}
	img = raidkon_ufsr_fs_image(fs);
	if (src.type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK) {
		zend_string *target = raidkon_ufsr_payload_read(img, &fs->clusters, src.content_offset, (int) src.size);

		raidkon_ufsr_resolved_entry_free(&src);
		zend_string_release(src_internal);
		ZVAL_STR(&copy_arg, destination);
		ZVAL_STR(&copy_ret, target);
		zend_call_method_with_2_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "symlinkTo", return_value, &copy_arg, &copy_ret);
		zend_string_release(target);
		zval_ptr_dtor(&copy_arg);
		zend_string_release(dst_internal);

		return;
	}
	{
		zend_string *content = raidkon_ufsr_payload_read(img, &fs->clusters, src.content_offset, (int) src.size);
		raidkon_ufsr_resolved_entry_t dst;

		// Обнуляем: resolve возвращает 0, не заполняя структуру, а
		// resolved_entry_free читает internal_path и symlink_target —
		// мусорные указатели дают release чужой памяти.
		memset(&dst, 0, sizeof(dst));
		if (raidkon_ufsr_fs_resolve(fs, dst_internal, &dst) && dst.type != RAIDKON_UFSR_CHILD_TYPE_FILE) {
			raidkon_ufsr_resolved_entry_free(&dst);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(content);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_FALSE;
		}
		memset(&dst, 0, sizeof(dst));
		if (raidkon_ufsr_fs_resolve(fs, dst_internal, &dst)) {
			raidkon_ufsr_resolved_entry_free(&dst);
		}
		ZVAL_STR_COPY(&copy_arg, destination);
		// ZVAL_STR_COPY, а не ZVAL_STR: content освобождается ниже, и
		// zval_ptr_dtor для content_arg освободил бы её повторно.
		ZVAL_STR_COPY(&content_arg, content);
		// copyTo возвращает bool, а не длину записи: putContent отдаёт число
		// записанных байт, и для пустого файла это 0 — вызывающий принимал
		// его за false (тест ждёт true).
		ZVAL_UNDEF(&copy_ret);
		zend_call_method_with_2_params(
			Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "putContent", &copy_ret, &copy_arg, &content_arg
		);
		RETVAL_BOOL(Z_TYPE(copy_ret) == IS_LONG && Z_LVAL(copy_ret) >= 0);
		if (Z_TYPE(copy_ret) != IS_UNDEF) {
			zval_ptr_dtor(&copy_ret);
		}
		zval_ptr_dtor(&content_arg);
		zend_string_release(content);
		zval_ptr_dtor(&copy_arg);
	}
	raidkon_ufsr_resolved_entry_free(&src);
	zend_string_release(src_internal);
	zend_string_release(dst_internal);
}

PHP_METHOD(raidkon_ufsr_fs, renameTo)
{
	zend_string *path, *destination;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *src_internal, *dst_internal;
	raidkon_ufsr_resolved_entry_t src, dst;
	raidkon_ufsr_image_object *img;
	zval arg1, arg2, ret;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(destination)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		RETURN_NULL();
	}
	src_internal = raidkon_ufsr_fs_to_internal(fs, path);
	dst_internal = raidkon_ufsr_fs_to_internal(fs, destination);
	if (!src_internal || !dst_internal) {
		if (src_internal) {
			zend_string_release(src_internal);
		}
		if (dst_internal) {
			zend_string_release(dst_internal);
		}
		RETURN_NULL();
	}
	if (zend_string_equals(src_internal, dst_internal)) {
		zend_string_release(src_internal);
		zend_string_release(dst_internal);
		RETURN_TRUE;
	}
	if (!raidkon_ufsr_fs_resolve(fs, src_internal, &src)) {
		zend_string_release(src_internal);
		zend_string_release(dst_internal);
		RETURN_NULL();
	}
	if (raidkon_ufsr_fs_resolve(fs, dst_internal, &dst)) {
		if (dst.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_resolved_entry_free(&dst);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_FALSE;
		}
		raidkon_ufsr_resolved_entry_free(&dst);
		ZVAL_STR_COPY(&arg1, destination);
		zend_call_method_with_1_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "unlink", &ret, &arg1);
		zval_ptr_dtor(&arg1);
		if (Z_TYPE(ret) != IS_TRUE) {
			zval_ptr_dtor(&ret);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&ret);
	}
	img = raidkon_ufsr_fs_image(fs);
	if (src.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		zval dir_opt, perm_zv, rec_zv;

		object_init_ex(&dir_opt, raidkon_fs_dir_option_ce);
		ZVAL_LONG(&perm_zv, 0755);
		ZVAL_FALSE(&rec_zv);
		zend_call_method_with_2_params(Z_OBJ(dir_opt), raidkon_fs_dir_option_ce, NULL, "__construct", NULL, &perm_zv, &rec_zv);
		zval_ptr_dtor(&perm_zv);
		zval_ptr_dtor(&rec_zv);
		ZVAL_STR_COPY(&arg1, destination);
		zend_call_method_with_2_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "mkdir", &ret, &arg1, &dir_opt);
		zval_ptr_dtor(&arg1);
		zval_ptr_dtor(&dir_opt);
		if (Z_TYPE(ret) != IS_TRUE) {
			zval_ptr_dtor(&ret);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&ret);
	} else if (src.type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK) {
		zend_string *target = raidkon_ufsr_payload_read(img, &fs->clusters, src.content_offset, (int) src.size);

		ZVAL_STR_COPY(&arg1, destination);
		ZVAL_STR(&arg2, target);
		zend_call_method_with_2_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "symlinkTo", &ret, &arg1, &arg2);
		zend_string_release(target);
		zval_ptr_dtor(&arg1);
		if (Z_TYPE(ret) != IS_TRUE) {
			zval_ptr_dtor(&ret);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&ret);
	} else {
		zend_string *content = raidkon_ufsr_payload_read(img, &fs->clusters, src.content_offset, (int) src.size);

		ZVAL_STR_COPY(&arg1, destination);
		ZVAL_STR(&arg2, content);
		zend_call_method_with_2_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "putContent", &ret, &arg1, &arg2);
		zend_string_release(content);
		zval_ptr_dtor(&arg1);
		if (Z_TYPE(ret) == IS_NULL) {
			zval_ptr_dtor(&ret);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_NULL();
		}
		if (!raidkon_ufsr_fs_mutate_attr(fs, destination, (int) src.mode, src.uid, src.gid, -1, -1)) {
			zval_ptr_dtor(&ret);
			raidkon_ufsr_resolved_entry_free(&src);
			zend_string_release(src_internal);
			zend_string_release(dst_internal);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&ret);
	}
	if (src.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		ZVAL_STR_COPY(&arg1, path);
		zend_call_method_with_1_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "rmdir", &ret, &arg1);
	} else {
		ZVAL_STR_COPY(&arg1, path);
		zend_call_method_with_1_params(Z_OBJ_P(getThis()), raidkon_ufsr_fs_ce, NULL, "unlink", &ret, &arg1);
	}
	zval_ptr_dtor(&arg1);
	raidkon_ufsr_resolved_entry_free(&src);
	zend_string_release(src_internal);
	zend_string_release(dst_internal);
	RETURN_ZVAL(&ret, 0, 1);
}

bool raidkon_ufsr_fs_resolve(
	raidkon_ufsr_fs_object *fs, zend_string *internal, raidkon_ufsr_resolved_entry_t *out
)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);

	if (!img || !internal) {
		return 0;
	}
	raidkon_ufsr_fs_maybe_refresh_size(fs);
	if (!raidkon_ufsr_path_resolve(img, &fs->superblock, &fs->clusters, internal, &fs->index_trusted, fs->allow_write, out)) {
		return 0;
	}
	if (!fs->index_trusted) {
		raidkon_ufsr_fs_reload_layout(fs);
	}

	return 1;
}

static void raidkon_ufsr_fs_after_mutation(raidkon_ufsr_fs_object *fs)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);

	if (!img) {
		return;
	}
	raidkon_ufsr_image_sync(img);
	raidkon_ufsr_fs_reload_layout(fs);
	fs->index_trusted = 1;
}

int raidkon_ufsr_fs_put_content_internal(
	raidkon_ufsr_fs_object *fs, zend_string *internal, const char *data, size_t data_len
)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);
	raidkon_ufsr_resolved_entry_t entry;

	if (!img) {
		return -1;
	}
	// Обнуляем перед resolve: он возвращает 0, не заполняя структуру, а
	// resolved_entry_free читает internal_path и symlink_target. Мусорные
	// указатели в них — это release чужой памяти (zend_mm_heap corrupted).
	memset(&entry, 0, sizeof(entry));
	if (raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		if (entry.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_resolved_entry_free(&entry);

			return -1;
		}
		if (!raidkon_ufsr_mutator_write_file_content(img, &fs->superblock, &fs->clusters, &entry, data, data_len)) {
			raidkon_ufsr_resolved_entry_free(&entry);

			return -1;
		}
		raidkon_ufsr_resolved_entry_free(&entry);
	} else {
		zend_string *parent = raidkon_ufsr_internal_path_dirname(internal);

		if (ZSTR_LEN(parent) > 0 && !raidkon_ufsr_fs_resolve(fs, parent, &entry)) {
			if (!raidkon_ufsr_mutator_ensure_directory(img, &fs->superblock, &fs->clusters, parent, 0755, 0, 0, 1)) {
				zend_string_release(parent);

				return -1;
			}
		}
		zend_string_release(parent);
		{
			zend_string *payload = zend_string_init(data, data_len, 0);
			bool ok = raidkon_ufsr_mutator_create_entry_exported(
				img, &fs->superblock, &fs->clusters, internal,
				RAIDKON_UFSR_CHILD_TYPE_FILE, 0644, 0, 0, payload
			);

			zend_string_release(payload);
			if (!ok) {
				return -1;
			}
		}
	}
	raidkon_ufsr_fs_after_mutation(fs);

	return (int) data_len;
}

static bool raidkon_ufsr_fs_write_mode_append(zval *option)
{
	zval mode_zv;

	if (!option || Z_TYPE_P(option) != IS_OBJECT || !raidkon_fs_write_option_ce || !raidkon_fs_write_mode_ce) {
		return 0;
	}
	if (!instanceof_function(Z_OBJCE_P(option), raidkon_fs_write_option_ce)) {
		return 0;
	}
	// Читаем свойство mode напрямую, а не через getMode().
	//
	// zend_call_method_with_0_params на повторном вызове с тем же
	// class_entry возвращал SUCCESS, но mode_zv оставался UNINITIALIZED —
	// режим определялся верно только когда функция вызывалась дважды подряд
	// (первый вызов в проверке, второй в ветке). Прямое чтение свойства
	// убирает зависимость от кеша методов.
	{
		zval rv;

		ZVAL_UNDEF(&mode_zv);
		zval *prop = zend_read_property(
			Z_OBJCE_P(option), Z_OBJ_P(option), "mode", sizeof("mode") - 1, 1, &rv
		);
		if (!prop || Z_TYPE_P(prop) != IS_OBJECT) {
			return 0;
		}
		ZVAL_COPY(&mode_zv, prop);
	}
	if (Z_TYPE(mode_zv) != IS_OBJECT || Z_OBJ(mode_zv)->ce != raidkon_fs_write_mode_ce) {
		zval_ptr_dtor(&mode_zv);
		return 0;
	}
	{
		zval *case_name = zend_enum_fetch_case_name(Z_OBJ(mode_zv));
		bool append = case_name && Z_TYPE_P(case_name) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(case_name), "Append");

		zval_ptr_dtor(&mode_zv);
		return append;
	}
}

static void raidkon_ufsr_fs_free_obj(zend_object *obj)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(obj);

	raidkon_ufsr_fs_untrack_live(obj);
	zval_ptr_dtor(&fs->image);
	if (fs->mount_path) {
		zend_string_release(fs->mount_path);
		fs->mount_path = NULL;
	}
	raidkon_ufsr_clusters_free(&fs->clusters);
	if (Z_TYPE(fs->pack_session_zv) != IS_UNDEF) {
		zval_ptr_dtor(&fs->pack_session_zv);
	}
	raidkon_ufsr_fs_detach_pack_session(fs);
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
	fs->pack_active = 0;
	ZVAL_UNDEF(&fs->pack_session_zv);
	fs->pack_session = NULL;
	fs->pack_session_obj = NULL;
	memset(&fs->clusters, 0, sizeof(fs->clusters));
	fs->std.handlers = &raidkon_ufsr_fs_handlers;
	raidkon_ufsr_fs_track_live(&fs->std);

	return &fs->std;
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_ufsr_fs_construct, 0, 0, 3)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, mountPath, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, allowWrite, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_fs_fromFile, 0, 1, raidkon\\unified\\fs\\provider\\ufsr\\UfsrFs, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, mount, IS_STRING, 0, "\"/container/app\"")
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, allowWrite, _IS_BOOL, 0, "false")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_getRootDir, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_isOwn, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_getContent, 0, 1, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\ReadOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_putContent, 0, 2, IS_LONG, 1)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\WriteOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_void, 0, 0, IS_VOID, 0)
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
	/* Реестр держит объект после уничтожения zval вызывающего.
	 * Отдельная аллокация, а не общий refcount с этим zval. */
	fs->mount_path = zend_string_init(ZSTR_VAL(mount), ZSTR_LEN(mount), 0);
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
	{
		zend_function *ctor = zend_hash_str_find_ptr(
			&raidkon_ufsr_fs_ce->function_table,
			ZEND_CONSTRUCTOR_FUNC_NAME,
			sizeof(ZEND_CONSTRUCTOR_FUNC_NAME) - 1
		);
		zval ctor_args[3];
		zval ctor_retval;

		ZVAL_COPY_VALUE(&ctor_args[0], &image_zv);
		ZVAL_COPY_VALUE(&ctor_args[1], &mount_zv);
		ZVAL_COPY_VALUE(&ctor_args[2], &allow_zv);
		if (ctor) {
			zend_call_known_function(ctor, Z_OBJ_P(return_value), raidkon_ufsr_fs_ce, &ctor_retval, 3, ctor_args, NULL);
			zval_ptr_dtor(&ctor_retval);
		}
		if (EG(exception)) {
			zval_ptr_dtor(&mount_zv);
			zval_ptr_dtor(&image_zv);
			RETURN_THROWS();
		}
	}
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
	zval *option = NULL;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_image_object *img;
	zend_string *canonical, *internal;
	raidkon_ufsr_resolved_entry_t entry;
	zend_string *data;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(path)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(option, raidkon_fs_read_option_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	(void) option;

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
	if (!raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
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

PHP_METHOD(raidkon_ufsr_fs, putContent)
{
	zend_string *path, *data;
	zval *option = NULL;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	int written;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_STR(path)
		Z_PARAM_STR(data)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OR_NULL(option)
	ZEND_PARSE_PARAMETERS_END();

	path = zend_string_copy(path);
	data = zend_string_copy(data);

	if (!fs->allow_write) {
		zend_string_release(path);
		zend_string_release(data);
		RETURN_NULL();
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		zend_string_release(path);
		zend_string_release(data);
		RETURN_NULL();
	}
	if (option && raidkon_ufsr_fs_write_mode_append(option)) {
		raidkon_ufsr_resolved_entry_t entry;
		zend_string *existing = ZSTR_EMPTY_ALLOC();

		if (raidkon_ufsr_fs_resolve(fs, internal, &entry) && entry.type != RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);

			existing = raidkon_ufsr_payload_read(img, &fs->clusters, entry.content_offset, (int) entry.size);
			raidkon_ufsr_resolved_entry_free(&entry);
		}
		{
			zend_string *merged = zend_string_alloc(ZSTR_LEN(existing) + ZSTR_LEN(data), 0);

			memcpy(ZSTR_VAL(merged), ZSTR_VAL(existing), ZSTR_LEN(existing));
			memcpy(ZSTR_VAL(merged) + ZSTR_LEN(existing), ZSTR_VAL(data), ZSTR_LEN(data));
			zend_string_release(existing);
			written = raidkon_ufsr_fs_put_content_internal(fs, internal, ZSTR_VAL(merged), ZSTR_LEN(merged));
			zend_string_release(merged);
		}
	} else if (fs->pack_active) {
		raidkon_ufsr_pack_session_object *session = raidkon_ufsr_fs_pack_session(fs);
		zval data_zv;

		if (!session) {
			zend_string_release(internal);
			zend_string_release(path);
			zend_string_release(data);
			RETURN_NULL();
		}
		ZVAL_STR_COPY(&data_zv, data);
		zend_hash_update(&session->staged, internal, &data_zv);
		written = (int) ZSTR_LEN(data);
	} else {
		written = raidkon_ufsr_fs_put_content_internal(fs, internal, ZSTR_VAL(data), ZSTR_LEN(data));
	}
	zend_string_release(internal);
	zend_string_release(path);
	zend_string_release(data);
	if (written < 0) {
		RETURN_NULL();
	}
	RETURN_LONG(written);
}

PHP_METHOD(raidkon_ufsr_fs, getInfo)
{
	zend_string *path;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	zval path_zv, entry_zv;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		raidkon_ufsr_fs_throw_not_found();
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		zend_string_release(internal);
		raidkon_ufsr_fs_throw_not_found();
		RETURN_THROWS();
	}
	// EntityInfo::getPath() возвращает PathInterface, а не строку:
	// тест вызывает getPath()->getInfo()->getBasename(). Раньше здесь
	// передавалась строка, и getInfo() на ней падал с «Call to a member
	// function getInfo() on string».
	{
		zend_function *of_fn = zend_hash_str_find_ptr(
			&raidkon_fs_path_ce->function_table, "of", sizeof("of") - 1
		);

		if (of_fn) {
			zval raw_zv;

			ZVAL_STR_COPY(&raw_zv, path);
			ZVAL_UNDEF(&path_zv);
			zend_call_known_function(
				of_fn, NULL, raidkon_fs_path_ce, &path_zv, 1, &raw_zv, NULL
			);
			zval_ptr_dtor(&raw_zv);
		} else {
			ZVAL_STR_COPY(&path_zv, path);
		}
	}
	raidkon_ufsr_bindings_resolved_to_zval(&entry, &entry_zv);
	raidkon_ufsr_entity_info_create_zval(&path_zv, &entry_zv, entry.symlink_target, fs->allow_write, return_value);
	zval_ptr_dtor(&path_zv);
	zval_ptr_dtor(&entry_zv);
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(internal);
}

static bool raidkon_ufsr_fs_is_own_path(raidkon_ufsr_fs_object *fs, zend_string *path)
{
	zend_string *canonical = raidkon_ufsr_path_absolute(path);
	bool ok;

	if (zend_string_equals(canonical, fs->mount_path)) {
		zend_string_release(canonical);

		return 1;
	}
	ok = ZSTR_LEN(canonical) > ZSTR_LEN(fs->mount_path) + 1
		&& strncmp(ZSTR_VAL(canonical), ZSTR_VAL(fs->mount_path), ZSTR_LEN(fs->mount_path)) == 0
		&& ZSTR_VAL(canonical)[ZSTR_LEN(fs->mount_path)] == '/';
	zend_string_release(canonical);

	return ok;
}

PHP_METHOD(raidkon_ufsr_fs, hash)
{
	zend_string *path, *algorithm;
	zval content, args[2], ret;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(algorithm)
	ZEND_PARSE_PARAMETERS_END();

	{
		// zend_call_method_with_1_params ожидает zval *, а path после
		// Z_PARAM_STR — это zend_string *. Передача строки напрямую —
		// несовместимый тип аргумента: GCC 14 (Alpine) считает это ошибкой.
		zval path_zv;
		ZVAL_STR_COPY(&path_zv, path);

		zend_call_method_with_1_params(
			Z_OBJ_P(getThis()), Z_OBJCE_P(getThis()), NULL, "getContent", &content, &path_zv
		);
		zval_ptr_dtor(&path_zv);
	}
	if (EG(exception) || Z_TYPE(content) != IS_STRING) {
		zval_ptr_dtor(&content);
		RETURN_NULL();
	}
	{
		zval func;

		ZVAL_STRING(&func, "hash");
		ZVAL_STR_COPY(&args[0], algorithm);
		ZVAL_COPY(&args[1], &content);
		if (call_user_function(CG(function_table), NULL, &func, &ret, 2, args) != SUCCESS
			|| Z_TYPE(ret) != IS_STRING) {
			zval_ptr_dtor(&func);
			zval_ptr_dtor(&content);
			zval_ptr_dtor(&args[0]);
			zval_ptr_dtor(&args[1]);
			RETURN_NULL();
		}
		zval_ptr_dtor(&func);
	}
	zval_ptr_dtor(&content);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_ZVAL(&ret, 0, 1);
}

PHP_METHOD(raidkon_ufsr_fs, realpath)
{
	zend_string *path;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	zend_string *internal;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_ufsr_fs_is_own_path(fs, path)) {
		RETURN_NULL();
	}
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		RETURN_NULL();
	}
	{
		raidkon_ufsr_resolved_entry_t entry;

		if (!raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
			zend_string_release(internal);
			RETURN_NULL();
		}
		raidkon_ufsr_resolved_entry_free(&entry);
	}
	{
		zend_string *out = raidkon_ufsr_internal_path_from_internal(fs->mount_path, internal);

		zend_string_release(internal);
		RETURN_STR(out);
	}
}

PHP_METHOD(raidkon_ufsr_fs, diskFreeSpace)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_image_object *img = raidkon_ufsr_fs_image(fs);

	raidkon_ufsr_fs_maybe_refresh_size(fs);
	RETURN_DOUBLE((double) raidkon_ufsr_freelist_total_free_bytes(img, &fs->clusters, &fs->superblock));
}

PHP_METHOD(raidkon_ufsr_fs, diskTotalSpace)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	raidkon_ufsr_fs_maybe_refresh_size(fs);
	RETURN_DOUBLE((double) fs->superblock.size);
}

PHP_METHOD(raidkon_ufsr_fs, isBuffering)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(fs->pack_active);
}

PHP_METHOD(raidkon_ufsr_fs, startBuffering)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	if (fs->pack_active) {
		return;
	}
	raidkon_ufsr_fs_staging_begin(fs);
}

typedef struct {
	zend_string *internal;
	zend_string *data;
} raidkon_ufsr_staged_flush_item_t;

PHP_METHOD(raidkon_ufsr_fs, stopBuffering)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_pack_session_object *session;
	zend_string *key;
	zval *val;
	raidkon_ufsr_staged_flush_item_t *items = NULL;
	int item_count = 0;
	int item_cap = 0;
	int i;

	if (!fs->pack_active) {
		return;
	}
	session = raidkon_ufsr_fs_pack_session(fs);
	if (!session) {
		fs->pack_active = 0;
		return;
	}
	fs->pack_active = 0;

	ZEND_HASH_FOREACH_STR_KEY_VAL(&session->staged, key, val) {
		if (!key || Z_TYPE_P(val) != IS_STRING) {
			continue;
		}
		if (item_count >= item_cap) {
			item_cap = item_cap ? item_cap * 2 : 4;
			items = erealloc(items, (size_t) item_cap * sizeof(*items));
		}
		items[item_count].internal = zend_string_copy(key);
		items[item_count].data = zend_string_copy(Z_STR_P(val));
		item_count++;
	} ZEND_HASH_FOREACH_END();

	if (item_count > 1) {
		// qsort, а не zend_sort: последний требует необязательный swap-колбэк,
		// и с NULL на массиве больше 1 элемента уходит в zend_insert_sort,
		// который вызывает NULL как функцию — SIGSEGV на stopBuffering при
		// 12 файлах в буфере. Компаратор уже совместим с qsort.
		qsort(
			items, (size_t) item_count, sizeof(*items),
			raidkon_ufsr_pack_session_staged_path_compare
		);
	}
	for (i = 0; i < item_count; i++) {
		(void) raidkon_ufsr_fs_put_content_internal(
			fs, items[i].internal, ZSTR_VAL(items[i].data), ZSTR_LEN(items[i].data)
		);
		zend_string_release(items[i].internal);
		zend_string_release(items[i].data);
	}
	if (items) {
		efree(items);
	}
	raidkon_ufsr_fs_staging_end(fs);
}

PHP_METHOD(raidkon_ufsr_fs, open)
{
	zend_string *path, *mode;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_image_object *img;
	zend_string *internal;
	raidkon_ufsr_resolved_entry_t entry;
	bool have_entry = 0;
	raidkon_ufsr_content_stream_object *stream;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(mode)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_fs_image(fs);
	internal = raidkon_ufsr_fs_to_internal(fs, path);
	if (!internal) {
		RETURN_NULL();
	}
	if (raidkon_ufsr_fs_resolve(fs, internal, &entry)) {
		if (entry.type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_resolved_entry_free(&entry);
			zend_string_release(internal);
			RETURN_NULL();
		}
		have_entry = 1;
	}
	object_init_ex(return_value, raidkon_ufsr_content_stream_ce);
	stream = (raidkon_ufsr_content_stream_object *) ((char *) Z_OBJ_P(return_value) - XtOffsetOf(raidkon_ufsr_content_stream_object, std));
	stream->mode = zend_string_copy(mode);
	stream->uri = zend_string_copy(path);
	stream->native_io = 1;
	// Режим 'a' дописывает, а не перезаписывает. Поле ставится здесь, а не
	// только в raidkon_ufsr_cs_new_object: open создаёт объект через
	// object_init_ex и конструктор не проходит.
	stream->append_mode = strchr(ZSTR_VAL(mode), 'a') != NULL;
	ZVAL_OBJ_COPY(&stream->owner_fs, Z_OBJ_P(getThis()));
	stream->owner_path = zend_string_copy(path);
	if (have_entry) {
		stream->size = (int) entry.size;
		stream->native_content_offset = entry.content_offset;
		stream->native_logical_size = (int64_t) entry.size;
		if (strchr(ZSTR_VAL(mode), 'w') && !strchr(ZSTR_VAL(mode), 'a')) {
			stream->size = 0;
			stream->write_buffer = ZSTR_EMPTY_ALLOC();
		} else {
			// Буфер нужен и для 'a': append дописывает к текущему содержимому,
			// а без буфера терял его (write_buffer пуст — в файл уходили только
			// новые байты). Раньше условие требовало 'r' или '+', и режим 'a'
			// оставался с пустым буфером.
			stream->write_buffer = raidkon_ufsr_payload_read(img, &fs->clusters, entry.content_offset, (int) entry.size);
			stream->size = (int) ZSTR_LEN(stream->write_buffer);
		}
		raidkon_ufsr_resolved_entry_free(&entry);
	} else {
		stream->size = 0;
		stream->native_content_offset = 0;
		stream->native_logical_size = 0;
		if (!fs->allow_write) {
			zend_string_release(internal);
			zval_ptr_dtor(return_value);
			RETURN_NULL();
		}
		stream->write_buffer = ZSTR_EMPTY_ALLOC();
	}
	zend_string_release(internal);
}
PHP_METHOD(raidkon_ufsr_fs, isUpload)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_fs, moveUpload)
{
	RETURN_FALSE;
}
PHP_METHOD(raidkon_ufsr_fs, clearCache)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));

	raidkon_ufsr_fs_recover_object(fs);
	fs->index_trusted = 1;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_fs_initRegistryFiles, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, registry, raidkon\\unified\\fs\\interfaces\\RegistryFilesInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_fs, initRegistryFiles)
{
	zval *registry_zv;
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(registry_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (!fs->allow_write) {
		zend_throw_exception(zend_ce_exception, "registry init requires write", 0);
		RETURN_THROWS();
	}
	img = raidkon_ufsr_fs_image(fs);
	if (!img) {
		zend_throw_exception(zend_ce_exception, "UFSR image missing", 0);
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_image_packer_pack(img, registry_zv, &fs->superblock, &fs->clusters)) {
		RETURN_THROWS();
	}
	fs->index_trusted = 1;
}
static const zend_function_entry raidkon_ufsr_fs_methods[] = {
	ZEND_ME(raidkon_ufsr_fs, __construct, arginfo_raidkon_ufsr_fs_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, fromFile, arginfo_raidkon_ufsr_fs_fromFile, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_fs, getRootDir, arginfo_raidkon_ufsr_fs_getRootDir, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, isOwn, arginfo_raidkon_ufsr_fs_isOwn, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, entities, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, getContent, arginfo_raidkon_ufsr_fs_getContent, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, putContent, arginfo_raidkon_ufsr_fs_putContent, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, getInfo, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, open, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, hash, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, setChmod, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, setChown, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, setChgrp, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, touch, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, unlink, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, mkdir, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, rmdir, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, renameTo, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, copyTo, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, linkTo, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, symlinkTo, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, realpath, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, diskFreeSpace, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, diskTotalSpace, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, isBuffering, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, startBuffering, arginfo_raidkon_ufsr_void, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, stopBuffering, arginfo_raidkon_ufsr_void, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, isUpload, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, moveUpload, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, clearCache, arginfo_raidkon_ufsr_fs_clearCache, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_fs, initRegistryFiles, arginfo_raidkon_ufsr_fs_initRegistryFiles, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

static HashTable *raidkon_ufsr_fs_get_gc(zend_object *object, zval **gc_data, int *gc_count)
{
	raidkon_ufsr_fs_object *fs = raidkon_ufsr_fs_from_obj(object);
	int count = 0;

	gc_data[count++] = &fs->image;
	if (Z_TYPE(fs->pack_session_zv) != IS_UNDEF) {
		gc_data[count++] = &fs->pack_session_zv;
	}
	*gc_count = count;

	return NULL;
}

void raidkon_ufsr_register_fs_class(void)
{
	zend_class_entry ce;

	raidkon_ufsr_fs_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_fs_handlers.offset = XtOffsetOf(raidkon_ufsr_fs_object, std);
	raidkon_ufsr_fs_handlers.free_obj = raidkon_ufsr_fs_free_obj;
	raidkon_ufsr_fs_handlers.get_gc = raidkon_ufsr_fs_get_gc;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "UfsrFs", raidkon_ufsr_fs_methods);
	raidkon_ufsr_fs_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_fs_ce->create_object = raidkon_ufsr_fs_create_obj;
	zend_declare_class_constant_stringl(
		raidkon_ufsr_fs_ce, "PACK_MOUNT", sizeof("PACK_MOUNT") - 1,
		RAIDKON_UFSR_PACK_MOUNT, sizeof(RAIDKON_UFSR_PACK_MOUNT) - 1
	);
}

void raidkon_ufsr_attach_fs_interface(void)
{
	/* FsInterface attached in raidkon_ufsr_late_minit() after spl interfaces register. */
}
