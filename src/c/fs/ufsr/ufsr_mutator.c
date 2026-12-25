#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_smart_str.h"
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <time.h>

zend_class_entry *raidkon_ufsr_image_mutator_ce;

static zend_object_handlers raidkon_ufsr_mutator_handlers;

static inline raidkon_ufsr_image_mutator_object *raidkon_ufsr_mutator_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_image_mutator_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_image_mutator_object, std));
}

static void raidkon_ufsr_mutator_free_obj(zend_object *obj)
{
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(obj);

	raidkon_ufsr_clusters_free(&m->clusters);
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_ufsr_mutator_create_obj(zend_class_entry *ce)
{
	raidkon_ufsr_image_mutator_object *m;

	m = ecalloc(1, sizeof(*m));
	zend_object_std_init(&m->std, ce);
	object_properties_init(&m->std, ce);
	memset(&m->clusters, 0, sizeof(m->clusters));
	m->std.handlers = &raidkon_ufsr_mutator_handlers;

	return &m->std;
}

static void raidkon_ufsr_mutator_refresh(raidkon_ufsr_image_mutator_object *m)
{
	if (!m->image) {
		return;
	}
	raidkon_ufsr_superblock_read(m->image, &m->superblock);
	raidkon_ufsr_clusters_free(&m->clusters);
	raidkon_ufsr_clusters_from_image(m->image, &m->superblock, &m->clusters);
}

// raidkon_ufsr_mutator_init_stack — заполнить мутатор и разобрать clusters.
//
// Возвращает false, если clusters не прочитались. Раньше результат
// игнорировался: при неудаче (короткое чтение, битый clusters_length)
// m.clusters оставался обнулённым, и первый же clusters_page_size_bytes
// разыменовывал NULL — SIGSEGV на unlink после putContent.
static bool raidkon_ufsr_mutator_init_stack(
	raidkon_ufsr_image_mutator_object *m,
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_superblock_t *sb
)
{
	memset(m, 0, sizeof(*m));
	m->image = img;
	m->superblock = *sb;

	return raidkon_ufsr_clusters_from_image(img, &m->superblock, &m->clusters);
}

static void raidkon_ufsr_mutator_deinit_stack(raidkon_ufsr_image_mutator_object *m)
{
	raidkon_ufsr_clusters_free(&m->clusters);
}

static uint64_t raidkon_ufsr_mutator_allocate_payload_page(
	raidkon_ufsr_image_mutator_object *m,
	uint64_t parent_page,
	const char *type,
	int need_bytes,
	uint64_t exclude_start,
	uint64_t exclude_end
)
{
	int attempt;

	for (attempt = 0; attempt < 8; attempt++) {
		uint64_t offset = raidkon_ufsr_freelist_allocate(m->image, &m->clusters, &m->superblock, type, need_bytes);

		if (offset == 0) {
			return 0;
		}
		if (exclude_start == 0 && exclude_end == 0
			|| offset + (uint64_t) need_bytes <= exclude_start
			|| offset >= exclude_end) {
			return offset;
		}
		{
			uint64_t tail = m->superblock.size;

			if (!raidkon_ufsr_freelist_grow_image(m->image, &m->clusters, &m->superblock, type, need_bytes)) {
				return 0;
			}

			return tail;
		}
	}
	raidkon_ufsr_throw_runtime("cannot allocate payload outside directory children");

	return 0;
}

static bool raidkon_ufsr_mutator_create_entry_impl(
	raidkon_ufsr_image_mutator_object *m,
	zend_string *internal_path,
	int child_type,
	int mode,
	int uid,
	int gid,
	zend_string *payload
)
{
	zend_string *name = raidkon_ufsr_internal_path_basename(internal_path);
	uint64_t parent_page = raidkon_ufsr_directory_parent_page_for_internal(m->image, &m->superblock, &m->clusters, internal_path);
	int child_size = raidkon_ufsr_child_size_bytes(&m->clusters, child_type, name);
	raidkon_ufsr_directory_header_t dir_header;
	uint64_t exclude_start;
	uint64_t exclude_end;
	int page_type;
	raidkon_ufsr_payload_plan_t plan;
	uint64_t child_offset;
	zend_string *encoded;

	if (parent_page == 0) {
		zend_string_release(name);

		return 0;
	}
	if (!raidkon_ufsr_directory_read_header(m->image, &m->clusters, parent_page, &dir_header)) {
		zend_string_release(name);

		return 0;
	}
	exclude_start = (uint64_t) dir_header.children_start;
	exclude_end = dir_header.end_offset + (uint64_t) child_size;
	page_type = child_type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? RAIDKON_UFSR_PAGE_TYPE_DIR
		: (child_type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK ? RAIDKON_UFSR_PAGE_TYPE_SYMLINK : RAIDKON_UFSR_PAGE_TYPE_FILE);
	memset(&plan, 0, sizeof(plan));
	if (child_type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		int header_size = raidkon_ufsr_page_header_size(RAIDKON_UFSR_PAGE_TYPE_DIR, &m->clusters, false);
		int cluster_type;
		int page_size;
		uint64_t content_offset;
		zend_string *page;

		cluster_type = raidkon_ufsr_clusters_pick_dir_cluster(&m->clusters, (int) ZSTR_LEN(internal_path) + 16, header_size);
		page_size = raidkon_ufsr_clusters_page_size_bytes(&m->clusters, RAIDKON_UFSR_PAGE_TYPE_DIR, cluster_type);
		content_offset = raidkon_ufsr_mutator_allocate_payload_page(m, parent_page, "dir", page_size, exclude_start, exclude_end);
		if (content_offset == 0) {
			raidkon_ufsr_directory_header_free(&dir_header);
			zend_string_release(name);

			return 0;
		}
		{
			uint64_t end_offset = content_offset + (uint64_t) header_size + 16 + ZSTR_LEN(internal_path);
			smart_str final_bytes = {0};
			zend_string *p1 = raidkon_ufsr_wire_pack_u64le(ZSTR_LEN(internal_path));
			zend_string *p2 = raidkon_ufsr_wire_pack_u64le(end_offset);

			smart_str_appendl(&final_bytes, ZSTR_VAL(p1), ZSTR_LEN(p1));
			smart_str_appendl(&final_bytes, ZSTR_VAL(internal_path), ZSTR_LEN(internal_path));
			smart_str_appendl(&final_bytes, ZSTR_VAL(p2), ZSTR_LEN(p2));
			zend_string_release(p1);
			zend_string_release(p2);
			smart_str_0(&final_bytes);
			page = raidkon_ufsr_page_encode_first(
				RAIDKON_UFSR_PAGE_TYPE_DIR, cluster_type, &m->clusters, 0,
				ZSTR_VAL(final_bytes.s), ZSTR_LEN(final_bytes.s)
			);
			smart_str_free(&final_bytes);
			raidkon_ufsr_image_write(m->image, (int) content_offset, ZSTR_VAL(page), ZSTR_LEN(page));
			zend_string_release(page);
		}
		plan.cluster_type = cluster_type;
		plan.page_type = RAIDKON_UFSR_PAGE_TYPE_DIR;
		plan.pages = 1;
		plan.total_bytes = 0;
		plan.page_offsets = ecalloc(1, sizeof(int64_t));
		plan.page_offsets[0] = (int64_t) content_offset;
		plan.page_offset_count = 1;
	} else {
		if (!raidkon_ufsr_payload_allocate_and_write(
			m->image, &m->clusters, &m->superblock, page_type,
			ZSTR_VAL(payload), ZSTR_LEN(payload), parent_page, exclude_end, &plan
		)) {
			raidkon_ufsr_directory_header_free(&dir_header);
			zend_string_release(name);

			return 0;
		}
	}
	child_offset = raidkon_ufsr_directory_reserve_child(m->image, &m->clusters, &m->superblock, parent_page, child_size);
	if (child_offset == 0) {
		raidkon_ufsr_payload_plan_free(&plan);
		raidkon_ufsr_directory_header_free(&dir_header);
		zend_string_release(name);

		return 0;
	}
	encoded = raidkon_ufsr_child_encode(
		&m->clusters, child_type, mode, uid, gid, name, ZSTR_LEN(payload),
		plan.cluster_type, plan.pages, (uint64_t) plan.page_offsets[0], (int) time(NULL)
	);
	raidkon_ufsr_directory_write_bytes(m->image, &m->clusters, &m->superblock, parent_page, child_offset, ZSTR_VAL(encoded), ZSTR_LEN(encoded));
	zend_string_release(encoded);
	raidkon_ufsr_index_insert(
		m->image, &m->clusters, &m->superblock, internal_path,
		parent_page, child_offset, (uint64_t) plan.page_offsets[0]
	);
	raidkon_ufsr_payload_plan_free(&plan);
	raidkon_ufsr_directory_header_free(&dir_header);
	zend_string_release(name);

	return 1;
}

static bool raidkon_ufsr_mutator_with_lock(
	raidkon_ufsr_image_mutator_object *m,
	bool (*fn)(raidkon_ufsr_image_mutator_object *m, void *ctx),
	void *ctx
)
{
	int attempt;

	for (attempt = 0; attempt < 40; attempt++) {
		if (raidkon_ufsr_image_flock(m->image, LOCK_EX | LOCK_NB)) {
			bool ok = fn(m, ctx);

			raidkon_ufsr_image_sync(m->image);
			raidkon_ufsr_image_flock(m->image, LOCK_UN);
			raidkon_ufsr_sidecar_cleanup_locks(m->image, &m->clusters, &m->superblock);
			raidkon_ufsr_mutator_refresh(m);

			return ok;
		}
		usleep((useconds_t)(50000 * (1 << (attempt < 6 ? attempt : 6))));
		raidkon_ufsr_mutator_refresh(m);
	}
	raidkon_ufsr_throw_runtime("cannot lock UFSR image");

	return 0;
}

static bool raidkon_ufsr_mutator_write_file_content_impl(raidkon_ufsr_image_mutator_object *m, void *raw_ctx)
{
	struct {
		raidkon_ufsr_resolved_entry_t *entry;
		const char *data;
		size_t len;
	} *ctx = raw_ctx;

	raidkon_ufsr_payload_plan_t plan;

	memset(&plan, 0, sizeof(plan));
	if (!raidkon_ufsr_payload_rewrite_existing(m->image, &m->clusters, &m->superblock, ctx->entry, ctx->data, ctx->len, &plan)) {
		return 0;
	}
	raidkon_ufsr_payload_plan_free(&plan);

	return raidkon_ufsr_child_patch_times(m->image, ctx->entry->child_offset, (int) time(NULL), (int) time(NULL), (int) time(NULL));
}

bool raidkon_ufsr_mutator_write_file_content(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_resolved_entry_t *entry,
	const char *data,
	size_t len
)
{
	raidkon_ufsr_image_mutator_object m;
	struct {
		raidkon_ufsr_resolved_entry_t *entry;
		const char *data;
		size_t len;
	} ctx = { (raidkon_ufsr_resolved_entry_t *) entry, data, len };

	(void) clusters;
	if (!raidkon_ufsr_mutator_init_stack(&m, img, sb)) {
		return 0;
	}

	if (!raidkon_ufsr_mutator_with_lock(&m, raidkon_ufsr_mutator_write_file_content_impl, &ctx)) {
		raidkon_ufsr_mutator_deinit_stack(&m);

		return 0;
	}
	*sb = m.superblock;
	raidkon_ufsr_mutator_deinit_stack(&m);

	return 1;
}

static bool raidkon_ufsr_mutator_delete_entry_impl(raidkon_ufsr_image_mutator_object *m, void *raw_ctx)
{
	struct {
		zend_string *internal_path;
		raidkon_ufsr_resolved_entry_t *entry;
	} *ctx = raw_ctx;
	raidkon_ufsr_child_record_t child;
	int page_type;
	zval names;

	if (ctx->entry->type == RAIDKON_UFSR_CHILD_TYPE_DIR) {
		array_init(&names);
		raidkon_ufsr_directory_list_active_child_names(m->image, &m->clusters, ctx->entry->content_offset, &names);
		if (zend_hash_num_elements(Z_ARRVAL(names)) > 0) {
			zval_ptr_dtor(&names);
			raidkon_ufsr_throw_runtime("ENOTEMPTY");

			return 0;
		}
		zval_ptr_dtor(&names);
	}
	if (!raidkon_ufsr_child_read(m->image, &m->clusters, ctx->entry->child_offset, &child)) {
		return 0;
	}
	page_type = ctx->entry->type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? RAIDKON_UFSR_PAGE_TYPE_DIR
		: (ctx->entry->type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK ? RAIDKON_UFSR_PAGE_TYPE_SYMLINK : RAIDKON_UFSR_PAGE_TYPE_FILE);
	raidkon_ufsr_freelist_release_chain(
		m->image, &m->clusters, &m->superblock, ctx->entry->content_offset,
		child.pages, page_type, child.cluster_type
	);
	raidkon_ufsr_child_record_free(&child);
	if (!raidkon_ufsr_child_patch_deleted(m->image, ctx->entry->child_offset, 1)) {
		return 0;
	}

	return raidkon_ufsr_index_remove(m->image, &m->clusters, &m->superblock, ctx->internal_path);
}

bool raidkon_ufsr_mutator_delete_entry(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	const raidkon_ufsr_resolved_entry_t *entry
)
{
	raidkon_ufsr_image_mutator_object m;
	struct {
		zend_string *internal_path;
		raidkon_ufsr_resolved_entry_t *entry;
	} ctx = { internal_path, (raidkon_ufsr_resolved_entry_t *) entry };

	(void) clusters;
	if (!raidkon_ufsr_mutator_init_stack(&m, img, sb)) {
		return 0;
	}

	if (!raidkon_ufsr_mutator_with_lock(&m, raidkon_ufsr_mutator_delete_entry_impl, &ctx)) {
		raidkon_ufsr_mutator_deinit_stack(&m);

		return 0;
	}
	*sb = m.superblock;
	raidkon_ufsr_mutator_deinit_stack(&m);

	return 1;
}

static bool raidkon_ufsr_mutator_ensure_directory_impl(raidkon_ufsr_image_mutator_object *m, void *raw_ctx)
{
	struct {
		zend_string *internal_path;
		int mode;
		int uid;
		int gid;
		bool recursive;
	} *ctx = raw_ctx;
	bool trusted = 1;
	raidkon_ufsr_resolved_entry_t existing;

	if (ZSTR_LEN(ctx->internal_path) == 0) {
		return 1;
	}
	if (raidkon_ufsr_path_resolve(m->image, &m->superblock, &m->clusters, ctx->internal_path, &trusted, 1, &existing)) {
		if (existing.type != RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_resolved_entry_free(&existing);
			raidkon_ufsr_throw_runtime("EEXIST");

			return 0;
		}
		raidkon_ufsr_resolved_entry_free(&existing);

		return 1;
	}
	if (ctx->recursive) {
		zend_string *parent = raidkon_ufsr_internal_path_dirname(ctx->internal_path);

		if (ZSTR_LEN(parent) > 0) {
			struct {
				zend_string *internal_path;
				int mode;
				int uid;
				int gid;
				bool recursive;
			} parent_ctx = { parent, ctx->mode, ctx->uid, ctx->gid, 1 };

			if (!raidkon_ufsr_mutator_ensure_directory_impl(m, &parent_ctx)) {
				zend_string_release(parent);

				return 0;
			}
		}
		zend_string_release(parent);
	}

	return raidkon_ufsr_mutator_create_entry_impl(m, ctx->internal_path, RAIDKON_UFSR_CHILD_TYPE_DIR, ctx->mode, ctx->uid, ctx->gid, ZSTR_EMPTY_ALLOC());
}

bool raidkon_ufsr_mutator_ensure_directory(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	int mode,
	int uid,
	int gid,
	bool recursive
)
{
	raidkon_ufsr_image_mutator_object m;
	struct {
		zend_string *internal_path;
		int mode;
		int uid;
		int gid;
		bool recursive;
	} ctx = { internal_path, mode, uid, gid, recursive };

	(void) clusters;
	if (!raidkon_ufsr_mutator_init_stack(&m, img, sb)) {
		return 0;
	}

	if (!raidkon_ufsr_mutator_with_lock(&m, raidkon_ufsr_mutator_ensure_directory_impl, &ctx)) {
		raidkon_ufsr_mutator_deinit_stack(&m);

		return 0;
	}
	*sb = m.superblock;
	raidkon_ufsr_mutator_deinit_stack(&m);

	return 1;
}

static bool raidkon_ufsr_mutator_mutate_metadata_impl(raidkon_ufsr_image_mutator_object *m, void *raw_ctx)
{
	struct {
		raidkon_ufsr_resolved_entry_t *entry;
		int mode;
		int uid;
		int gid;
		int mtime;
		int atime;
	} *ctx = raw_ctx;

	if (!raidkon_ufsr_child_patch_mode_owner(
		m->image, ctx->entry->child_offset, ctx->mode, ctx->uid, ctx->gid
	)) {
		return 0;
	}

	return raidkon_ufsr_child_patch_times(
		m->image, ctx->entry->child_offset, ctx->mtime, ctx->atime, (int) time(NULL)
	);
}

bool raidkon_ufsr_mutator_mutate_metadata(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_resolved_entry_t *entry,
	int mode,
	int uid,
	int gid,
	int mtime,
	int atime
)
{
	raidkon_ufsr_image_mutator_object m;
	struct {
		raidkon_ufsr_resolved_entry_t *entry;
		int mode;
		int uid;
		int gid;
		int mtime;
		int atime;
	} ctx = {
		(raidkon_ufsr_resolved_entry_t *) entry,
		mode, uid, gid, mtime, atime
	};

	(void) clusters;
	if (!raidkon_ufsr_mutator_init_stack(&m, img, sb)) {
		return 0;
	}

	if (!raidkon_ufsr_mutator_with_lock(&m, raidkon_ufsr_mutator_mutate_metadata_impl, &ctx)) {
		raidkon_ufsr_mutator_deinit_stack(&m);

		return 0;
	}
	*sb = m.superblock;
	raidkon_ufsr_mutator_deinit_stack(&m);

	return 1;
}

static bool raidkon_ufsr_mutator_create_entry_wrapper(raidkon_ufsr_image_mutator_object *m, void *raw_ctx)
{
	struct {
		zend_string *internal_path;
		int child_type;
		int mode;
		int uid;
		int gid;
		zend_string *payload;
	} *ctx = raw_ctx;

	return raidkon_ufsr_mutator_create_entry_impl(
		m, ctx->internal_path, ctx->child_type, ctx->mode, ctx->uid, ctx->gid, ctx->payload
	);
}

bool raidkon_ufsr_mutator_create_entry_exported(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	int child_type,
	int mode,
	int uid,
	int gid,
	zend_string *payload
)
{
	raidkon_ufsr_image_mutator_object m;
	struct {
		zend_string *internal_path;
		int child_type;
		int mode;
		int uid;
		int gid;
		zend_string *payload;
	} ctx = { internal_path, child_type, mode, uid, gid, payload };
	bool ok;

	(void) clusters;
	if (!raidkon_ufsr_mutator_init_stack(&m, img, sb)) {
		return 0;
	}
	ok = raidkon_ufsr_mutator_with_lock(&m, raidkon_ufsr_mutator_create_entry_wrapper, &ctx);
	if (ok) {
		*sb = m.superblock;
	}
	raidkon_ufsr_mutator_deinit_stack(&m);

	return ok;
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_ufsr_mutator_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_image_mutator, __construct)
{
	zval *image_zv;
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
	ZEND_PARSE_PARAMETERS_END();

	m->image = raidkon_ufsr_image_from_zval(image_zv);
	if (!m->image) {
		zend_throw_exception(zend_ce_exception, "UFSR image missing", 0);
		RETURN_THROWS();
	}
	raidkon_ufsr_mutator_refresh(m);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_mutator_createEntry, 0, 6, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, internalPath, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, childType, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, uid, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, gid, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, payload, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_image_mutator, createEntry)
{
	zend_string *internal_path, *payload;
	zend_long child_type, mode, uid, gid;
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));
	bool ok = 0;
	int attempt;

	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_STR(internal_path)
		Z_PARAM_LONG(child_type)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
		Z_PARAM_STR(payload)
	ZEND_PARSE_PARAMETERS_END();

	for (attempt = 0; attempt < 40; attempt++) {
		if (raidkon_ufsr_image_flock(m->image, LOCK_EX | LOCK_NB)) {
			ok = raidkon_ufsr_mutator_create_entry_impl(m, internal_path, (int) child_type, (int) mode, (int) uid, (int) gid, payload);
			raidkon_ufsr_image_sync(m->image);
			raidkon_ufsr_image_flock(m->image, LOCK_UN);
			raidkon_ufsr_sidecar_cleanup_locks(m->image, &m->clusters, &m->superblock);
			raidkon_ufsr_mutator_refresh(m);
			RETURN_BOOL(ok);
		}
		usleep((useconds_t)(50000 * (1 << (attempt < 6 ? attempt : 6))));
		raidkon_ufsr_mutator_refresh(m);
	}
	raidkon_ufsr_throw_runtime("cannot lock UFSR image");
	RETURN_THROWS();
}

PHP_METHOD(raidkon_ufsr_image_mutator, superblock)
{
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));

	raidkon_ufsr_superblock_to_zval(&m->superblock, return_value);
}

PHP_METHOD(raidkon_ufsr_image_mutator, refresh)
{
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));

	raidkon_ufsr_mutator_refresh(m);
}

PHP_METHOD(raidkon_ufsr_image_mutator, writeFileContent)
{
	zend_string *internal_path, *data;
	zval *entry_zv;
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_resolved_entry_t entry;
	struct {
		raidkon_ufsr_resolved_entry_t *entry;
		const char *data;
		size_t len;
	} ctx;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_STR(internal_path)
		Z_PARAM_ZVAL(entry_zv)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	(void) internal_path;
	if (!raidkon_ufsr_zval_to_resolved_entry(entry_zv, &entry)) {
		RETURN_THROWS();
	}
	ctx.entry = &entry;
	ctx.data = ZSTR_VAL(data);
	ctx.len = ZSTR_LEN(data);
	if (!raidkon_ufsr_mutator_with_lock(m, raidkon_ufsr_mutator_write_file_content_impl, &ctx)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	raidkon_ufsr_resolved_entry_free(&entry);
}

PHP_METHOD(raidkon_ufsr_image_mutator, deleteEntry)
{
	zend_string *internal_path;
	zval *entry_zv;
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_resolved_entry_t entry;
	struct {
		zend_string *internal_path;
		raidkon_ufsr_resolved_entry_t *entry;
	} ctx;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(internal_path)
		Z_PARAM_ZVAL(entry_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_ufsr_zval_to_resolved_entry(entry_zv, &entry)) {
		RETURN_THROWS();
	}
	ctx.internal_path = internal_path;
	ctx.entry = &entry;
	if (!raidkon_ufsr_mutator_with_lock(m, raidkon_ufsr_mutator_delete_entry_impl, &ctx)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	raidkon_ufsr_resolved_entry_free(&entry);
}

PHP_METHOD(raidkon_ufsr_image_mutator, ensureDirectory)
{
	zend_string *internal_path;
	zend_long mode, uid, gid;
	bool recursive = 0;
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));
	struct {
		zend_string *internal_path;
		int mode;
		int uid;
		int gid;
		bool recursive;
	} ctx;

	ZEND_PARSE_PARAMETERS_START(4, 5)
		Z_PARAM_STR(internal_path)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(recursive)
	ZEND_PARSE_PARAMETERS_END();

	ctx.internal_path = internal_path;
	ctx.mode = (int) mode;
	ctx.uid = (int) uid;
	ctx.gid = (int) gid;
	ctx.recursive = recursive;
	if (!raidkon_ufsr_mutator_with_lock(m, raidkon_ufsr_mutator_ensure_directory_impl, &ctx)) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_image_mutator, mutateMetadata)
{
	zval *entry_zv;
	zend_long mode = -1, uid = -1, gid = -1, mtime = -1, atime = -1;
	raidkon_ufsr_image_mutator_object *m = raidkon_ufsr_mutator_from_obj(Z_OBJ_P(getThis()));
	raidkon_ufsr_resolved_entry_t entry;
	struct {
		raidkon_ufsr_resolved_entry_t *entry;
		int mode;
		int uid;
		int gid;
		int mtime;
		int atime;
	} ctx;

	ZEND_PARSE_PARAMETERS_START(1, 6)
		Z_PARAM_ZVAL(entry_zv)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
		Z_PARAM_LONG(mtime)
		Z_PARAM_LONG(atime)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_ufsr_zval_to_resolved_entry(entry_zv, &entry)) {
		RETURN_THROWS();
	}
	ctx.entry = &entry;
	ctx.mode = (int) mode;
	ctx.uid = (int) uid;
	ctx.gid = (int) gid;
	ctx.mtime = (int) mtime;
	ctx.atime = (int) atime;
	if (!raidkon_ufsr_mutator_with_lock(m, raidkon_ufsr_mutator_mutate_metadata_impl, &ctx)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	raidkon_ufsr_resolved_entry_free(&entry);
}

static const zend_function_entry raidkon_ufsr_mutator_methods[] = {
	ZEND_ME(raidkon_ufsr_image_mutator, __construct, arginfo_raidkon_ufsr_mutator_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, createEntry, arginfo_raidkon_ufsr_mutator_createEntry, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, superblock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, refresh, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, writeFileContent, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, deleteEntry, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, ensureDirectory, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image_mutator, mutateMetadata, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_mutator_class(void)
{
	zend_class_entry ce;

	raidkon_ufsr_mutator_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_mutator_handlers.offset = XtOffsetOf(raidkon_ufsr_image_mutator_object, std);
	raidkon_ufsr_mutator_handlers.free_obj = raidkon_ufsr_mutator_free_obj;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ImageMutator", raidkon_ufsr_mutator_methods);
	raidkon_ufsr_image_mutator_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_image_mutator_ce->create_object = raidkon_ufsr_mutator_create_obj;
}
