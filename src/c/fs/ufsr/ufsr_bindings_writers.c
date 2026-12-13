#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "ufsr_bindings_helpers.h"
#include "Zend/zend_exceptions.h"
#include <fcntl.h>

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_ufsr_none, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_bool, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_ufsr_mixed, 0, 0, -1)
	ZEND_ARG_VARIADIC_INFO(0, arguments)
ZEND_END_ARG_INFO()

static bool raidkon_ufsr_read_obj_long(zval *obj, const char *prop, zend_long *out)
{
	zval rv;
	zval *zv;

	zv = zend_read_property(Z_OBJCE_P(obj), Z_OBJ_P(obj), prop, strlen(prop), 1, &rv);
	if (!zv || Z_TYPE_P(zv) != IS_LONG) {
		return 0;
	}
	*out = Z_LVAL_P(zv);

	return 1;
}

static bool raidkon_ufsr_read_obj_str(zval *obj, const char *prop, zend_string **out)
{
	zval rv;
	zval *zv;

	zv = zend_read_property(Z_OBJCE_P(obj), Z_OBJ_P(obj), prop, strlen(prop), 1, &rv);
	if (!zv || Z_TYPE_P(zv) != IS_STRING) {
		return 0;
	}
	*out = Z_STR_P(zv);
	zend_string_addref(*out);

	return 1;
}

bool raidkon_ufsr_zval_to_resolved_entry(zval *zv, raidkon_ufsr_resolved_entry_t *out)
{
	zend_long type, mode, uid, gid, atime, mtime, ctime, size, content_offset, parent_page_offset, child_offset;
	zend_string *internal_path = NULL;

	if (Z_TYPE_P(zv) != IS_OBJECT) {
		return 0;
	}
	memset(out, 0, sizeof(*out));
	if (!raidkon_ufsr_read_obj_str(zv, "internalPath", &internal_path)
		|| !raidkon_ufsr_read_obj_long(zv, "type", &type)
		|| !raidkon_ufsr_read_obj_long(zv, "mode", &mode)
		|| !raidkon_ufsr_read_obj_long(zv, "uid", &uid)
		|| !raidkon_ufsr_read_obj_long(zv, "gid", &gid)
		|| !raidkon_ufsr_read_obj_long(zv, "atime", &atime)
		|| !raidkon_ufsr_read_obj_long(zv, "mtime", &mtime)
		|| !raidkon_ufsr_read_obj_long(zv, "ctime", &ctime)
		|| !raidkon_ufsr_read_obj_long(zv, "size", &size)
		|| !raidkon_ufsr_read_obj_long(zv, "contentOffset", &content_offset)
		|| !raidkon_ufsr_read_obj_long(zv, "parentPageOffset", &parent_page_offset)
		|| !raidkon_ufsr_read_obj_long(zv, "childOffset", &child_offset)) {
		if (internal_path) {
			zend_string_release(internal_path);
		}

		return 0;
	}
	out->internal_path = internal_path;
	out->type = (int) type;
	out->mode = (uint32_t) mode;
	out->uid = (uint16_t) uid;
	out->gid = (uint16_t) gid;
	out->atime = (uint32_t) atime;
	out->mtime = (uint32_t) mtime;
	out->ctime = (uint32_t) ctime;
	out->size = (uint64_t) size;
	out->content_offset = (uint64_t) content_offset;
	out->parent_page_offset = (uint64_t) parent_page_offset;
	out->child_offset = (int64_t) child_offset;
	{
		zval symlink_rv;
		zval *symlink_zv;

		symlink_zv = zend_read_property(Z_OBJCE_P(zv), Z_OBJ_P(zv), "symlinkTarget", sizeof("symlinkTarget") - 1, 1, &symlink_rv);
		if (symlink_zv && Z_TYPE_P(symlink_zv) == IS_STRING) {
			out->symlink_target = zend_string_copy(Z_STR_P(symlink_zv));
		}
	}

	return 1;
}

/* DirectoryWriter */
PHP_METHOD(raidkon_ufsr_directory_writer, endOffsetFieldAbs)
{
	zval *image_zv, *clusters_zv;
	zend_long parent_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(parent_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) raidkon_ufsr_directory_end_offset_field_abs(img, &clusters, (uint64_t) parent_page_offset));
}

PHP_METHOD(raidkon_ufsr_directory_writer, reserveChild)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_long parent_page_offset, child_size;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	uint64_t offset;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_LONG(parent_page_offset)
		Z_PARAM_LONG(child_size)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	offset = raidkon_ufsr_directory_reserve_child(img, &clusters, &sb, (uint64_t) parent_page_offset, (int) child_size);
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
	if (offset == 0) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) offset);
}

PHP_METHOD(raidkon_ufsr_directory_writer, ensureChildrenCapacity)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_long parent_page_offset, required_end_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_LONG(parent_page_offset)
		Z_PARAM_LONG(required_end_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_directory_ensure_children_capacity(img, &clusters, &sb, (uint64_t) parent_page_offset, (uint64_t) required_end_offset)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
}

PHP_METHOD(raidkon_ufsr_directory_writer, childrenPhysicalEnd)
{
	zval *image_zv, *clusters_zv;
	zend_long parent_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(parent_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) raidkon_ufsr_directory_children_physical_end(img, &clusters, (uint64_t) parent_page_offset));
}

PHP_METHOD(raidkon_ufsr_directory_writer, writeBytes)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_long parent_page_offset, absolute_offset;
	zend_string *bytes;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_LONG(parent_page_offset)
		Z_PARAM_LONG(absolute_offset)
		Z_PARAM_STR(bytes)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_directory_write_bytes(img, &clusters, &sb, (uint64_t) parent_page_offset, (uint64_t) absolute_offset, ZSTR_VAL(bytes), ZSTR_LEN(bytes))) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
}

PHP_METHOD(raidkon_ufsr_directory_writer, listActiveChildNames)
{
	zval *image_zv, *clusters_zv;
	zend_long dir_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(dir_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	array_init(return_value);
	raidkon_ufsr_directory_list_active_child_names(img, &clusters, (uint64_t) dir_page_offset, return_value);
}

PHP_METHOD(raidkon_ufsr_directory_writer, parentPageForInternal)
{
	zval *image_zv, *superblock_zv, *clusters_zv;
	zend_string *internal_path;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	uint64_t page;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_STR(internal_path)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	page = raidkon_ufsr_directory_parent_page_for_internal(img, &sb, &clusters, internal_path);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	if (page == 0) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) page);
}

/* DirectoryReader */
PHP_METHOD(raidkon_ufsr_directory_reader, readHeader)
{
	zval *image_zv, *clusters_zv;
	zend_long parent_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_directory_header_t header;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(parent_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_directory_read_header(img, &clusters, (uint64_t) parent_page_offset, &header)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_bindings_directory_header_to_zval(&header, return_value);
	raidkon_ufsr_directory_header_free(&header);
}

PHP_METHOD(raidkon_ufsr_directory_reader, findChild)
{
	zval *image_zv, *clusters_zv;
	zend_long parent_page_offset;
	zend_string *name;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_child_record_t child;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(parent_page_offset)
		Z_PARAM_STR(name)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_directory_find_child(img, &clusters, (uint64_t) parent_page_offset, name, &child)) {
		RETURN_NULL();
	}
	raidkon_ufsr_bindings_child_to_zval(&child, return_value);
	raidkon_ufsr_child_record_free(&child);
}

struct raidkon_ufsr_each_child_ctx {
	zval *consumer;
};

static void raidkon_ufsr_each_child_php_consumer(raidkon_ufsr_child_record_t *child, void *raw_ctx)
{
	struct raidkon_ufsr_each_child_ctx *ctx = (struct raidkon_ufsr_each_child_ctx *) raw_ctx;
	zval child_zv, retval, callable;
	zend_fcall_info fci;
	zend_fcall_info_cache fcc;
	zval params[1];

	raidkon_ufsr_bindings_child_to_zval(child, &child_zv);
	ZVAL_COPY(&callable, ctx->consumer);
	if (zend_fcall_info_init(&callable, 0, &fci, &fcc, NULL, NULL) == SUCCESS) {
		params[0] = child_zv;
		fci.param_count = 1;
		fci.params = params;
		fci.retval = &retval;
		if (zend_call_function(&fci, &fcc) == SUCCESS && Z_TYPE(retval) != IS_UNDEF) {
			zval_ptr_dtor(&retval);
		}
	}
	zval_ptr_dtor(&callable);
	zval_ptr_dtor(&child_zv);
}

PHP_METHOD(raidkon_ufsr_directory_reader, eachChild)
{
	zval *image_zv, *clusters_zv, *consumer_zv;
	zend_long parent_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	struct raidkon_ufsr_each_child_ctx ctx;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(parent_page_offset)
		Z_PARAM_ZVAL(consumer_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	ctx.consumer = consumer_zv;
	raidkon_ufsr_directory_each_child(
		img, &clusters, (uint64_t) parent_page_offset, raidkon_ufsr_each_child_php_consumer, &ctx
	);
}

/* IndexReader */
PHP_METHOD(raidkon_ufsr_index_reader, readHeader)
{
	zval *image_zv, *clusters_zv;
	zend_long index_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_index_header_t header;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(index_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_index_read_header(img, &clusters, (uint64_t) index_page_offset, &header)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_bindings_index_header_to_zval(&header, return_value);
}

PHP_METHOD(raidkon_ufsr_index_reader, findRecordOffset)
{
	zval *image_zv, *clusters_zv;
	zend_long index_page_offset, hash;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	uint64_t record_offset;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(index_page_offset)
		Z_PARAM_LONG(hash)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_index_find_record_offset(img, &clusters, (uint64_t) index_page_offset, (uint64_t) hash, &record_offset)) {
		RETURN_NULL();
	}
	RETURN_LONG((zend_long) record_offset);
}

PHP_METHOD(raidkon_ufsr_index_reader, readRecord)
{
	zend_long record_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_index_record_t rec;
	zval *image_zv;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(record_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_index_read_record(img, (uint64_t) record_offset, &rec)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_bindings_index_record_to_zval(&rec, return_value);
	raidkon_ufsr_index_record_free(&rec);
}

/* IndexWriter */
PHP_METHOD(raidkon_ufsr_index_writer, allocateRecord)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_string *path;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	uint64_t offset;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	offset = raidkon_ufsr_index_allocate_record(img, &clusters, &sb, path);
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
	RETURN_LONG((zend_long) offset);
}

PHP_METHOD(raidkon_ufsr_index_writer, writeRecord)
{
	zval *image_zv;
	zend_long record_offset, seed, parent_offset, inner_parent_offset, content_offset;
	zend_string *path;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(7, 7)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(record_offset)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(seed)
		Z_PARAM_LONG(parent_offset)
		Z_PARAM_LONG(inner_parent_offset)
		Z_PARAM_LONG(content_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_index_write_record(
		img, (uint64_t) record_offset, path, (uint64_t) seed,
		(uint64_t) parent_offset, (uint64_t) inner_parent_offset, (uint64_t) content_offset
	)) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_index_writer, insert)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_string *path;
	zend_long parent_offset, child_offset, content_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(7, 7)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(parent_offset)
		Z_PARAM_LONG(child_offset)
		Z_PARAM_LONG(content_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_index_insert(
		img, &clusters, &sb, path, (uint64_t) parent_offset,
		(uint64_t) child_offset, (uint64_t) content_offset
	)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

PHP_METHOD(raidkon_ufsr_index_writer, remove)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_string *path;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_index_remove(img, &clusters, &sb, path)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

/* PayloadWriter */
PHP_METHOD(raidkon_ufsr_payload_writer, planChain)
{
	zval *clusters_zv;
	zend_long page_type, data_length;
	raidkon_ufsr_clusters_t clusters;
	int cluster_type, pages, need_bytes;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(data_length)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_payload_plan_chain(&clusters, (int) page_type, (int) data_length, &cluster_type, &pages, &need_bytes);
	array_init(return_value);
	add_assoc_long(return_value, "cluster_type", cluster_type);
	add_assoc_long(return_value, "pages", pages);
	add_assoc_long(return_value, "need_bytes", need_bytes);
}

PHP_METHOD(raidkon_ufsr_payload_writer, allocateAndWrite)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_long page_type;
	zend_string *data;
	zend_long exclude_start = 0, exclude_end = 0;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_payload_plan_t plan;

	ZEND_PARSE_PARAMETERS_START(4, 6)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_STR(data)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(exclude_start)
		Z_PARAM_LONG(exclude_end)
	ZEND_PARSE_PARAMETERS_END();
	memset(&plan, 0, sizeof(plan));
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_payload_allocate_and_write(
		img, &clusters, &sb, (int) page_type, ZSTR_VAL(data), ZSTR_LEN(data),
		(uint64_t) exclude_start, (uint64_t) exclude_end, &plan
	)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
	raidkon_ufsr_bindings_payload_plan_to_zval(&plan, (int) page_type, return_value);
	raidkon_ufsr_payload_plan_free(&plan);
}

PHP_METHOD(raidkon_ufsr_payload_writer, rewriteExisting)
{
	zval *image_zv, *clusters_zv, *superblock_zv, *entry_zv;
	zend_string *data;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_resolved_entry_t entry;
	raidkon_ufsr_payload_plan_t plan;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_ZVAL(entry_zv)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();
	memset(&plan, 0, sizeof(plan));
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)
		|| !raidkon_ufsr_zval_to_resolved_entry(entry_zv, &entry)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_payload_rewrite_existing(img, &clusters, &sb, &entry, ZSTR_VAL(data), ZSTR_LEN(data), &plan)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	raidkon_ufsr_resolved_entry_free(&entry);
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
	raidkon_ufsr_bindings_payload_plan_to_zval(&plan, plan.page_type, return_value);
	raidkon_ufsr_payload_plan_free(&plan);
}

PHP_METHOD(raidkon_ufsr_payload_writer, canWriteInPlace)
{
	zval *entry_zv, *clusters_zv;
	zend_long new_size;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_resolved_entry_t entry;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_ZVAL(entry_zv)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(new_size)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)
		|| !raidkon_ufsr_zval_to_resolved_entry(entry_zv, &entry)) {
		RETURN_THROWS();
	}
	{
		bool ok = raidkon_ufsr_payload_can_write_in_place(&entry, &clusters, (int64_t) new_size);

		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_BOOL(ok);
	}
}

PHP_METHOD(raidkon_ufsr_payload_writer, writeInPlace)
{
	zval *image_zv, *clusters_zv, *entry_zv;
	zend_string *data;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_resolved_entry_t entry;
	raidkon_ufsr_child_record_t child;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_ZVAL(entry_zv)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)
		|| !raidkon_ufsr_zval_to_resolved_entry(entry_zv, &entry)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_read(img, &clusters, entry.child_offset, &child)) {
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_payload_write_in_place(img, &clusters, &entry, ZSTR_VAL(data), ZSTR_LEN(data))) {
		raidkon_ufsr_child_record_free(&child);
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_patch_payload_meta(
		img, &clusters, entry.child_offset, ZSTR_LEN(data),
		child.cluster_type, child.pages, entry.content_offset
	)) {
		raidkon_ufsr_child_record_free(&child);
		raidkon_ufsr_resolved_entry_free(&entry);
		RETURN_THROWS();
	}
	raidkon_ufsr_child_record_free(&child);
	raidkon_ufsr_resolved_entry_free(&entry);
}

/* PathResolver */
PHP_METHOD(raidkon_ufsr_path_resolver, resolve)
{
	zval *image_zv, *superblock_zv, *clusters_zv, *index_trusted_zv;
	zend_string *internal_path;
	bool allow_write;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_resolved_entry_t entry;
	bool trusted;

	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_STR(internal_path)
		Z_PARAM_ZVAL(index_trusted_zv)
		Z_PARAM_BOOL(allow_write)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	trusted = zend_is_true(index_trusted_zv);
	if (!raidkon_ufsr_path_resolve(img, &sb, &clusters, internal_path, &trusted, allow_write, &entry)) {
		RETURN_NULL();
	}
	ZVAL_BOOL(index_trusted_zv, trusted);
	raidkon_ufsr_superblock_to_zval(&sb, superblock_zv);
	raidkon_ufsr_bindings_resolved_to_zval(&entry, return_value);
	raidkon_ufsr_resolved_entry_free(&entry);
}

/* ChildRecord essentials */
PHP_METHOD(raidkon_ufsr_child_record, read)
{
	zval *image_zv, *clusters_zv;
	zend_long offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_child_record_t child;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_read(img, &clusters, (int) offset, &child)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_bindings_child_to_zval(&child, return_value);
	raidkon_ufsr_child_record_free(&child);
}

PHP_METHOD(raidkon_ufsr_child_record, sizeBytes)
{
	zval *clusters_zv;
	zend_long type;
	zend_string *name;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(type)
		Z_PARAM_STR(name)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG(raidkon_ufsr_child_size_bytes(&clusters, (int) type, name));
}

PHP_METHOD(raidkon_ufsr_child_record, encode)
{
	zval *clusters_zv;
	zend_long type, mode, uid, gid, size, cluster_type, pages, content_offset;
	zend_string *name;
	raidkon_ufsr_clusters_t clusters;
	zend_string *encoded;

	ZEND_PARSE_PARAMETERS_START(9, 9)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(type)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
		Z_PARAM_STR(name)
		Z_PARAM_LONG(size)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(pages)
		Z_PARAM_LONG(content_offset)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	encoded = raidkon_ufsr_child_encode(
		&clusters, (int) type, (int) mode, (int) uid, (int) gid, name,
		(uint64_t) size, (int) cluster_type, (int) pages, (uint64_t) content_offset, (int) time(NULL)
	);
	RETURN_STR(encoded);
}

PHP_METHOD(raidkon_ufsr_child_record, patchPayloadMeta)
{
	zval *image_zv, *clusters_zv;
	zend_long child_offset, size, cluster_type, pages, content_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(7, 7)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(child_offset)
		Z_PARAM_LONG(size)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(pages)
		Z_PARAM_LONG(content_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_patch_payload_meta(
		img, &clusters, (int64_t) child_offset, (uint64_t) size, (int) cluster_type,
		(int) pages, (uint64_t) content_offset
	)) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_child_record, patchDeleted)
{
	zval *image_zv;
	zend_long offset;
	bool deleted;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(offset)
		Z_PARAM_BOOL(deleted)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_patch_deleted(img, (int) offset, deleted)) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_child_record, patchTimes)
{
	zval *image_zv;
	zend_long offset, mtime, atime, ctime;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(mtime)
		Z_PARAM_LONG(atime)
		Z_PARAM_LONG(ctime)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_patch_times(img, (int) offset, (int) mtime, (int) atime, (int) ctime)) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_child_record, patchModeOwner)
{
	zval *image_zv;
	zend_long offset, mode, uid, gid;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_child_patch_mode_owner(img, (int) offset, (int) mode, (int) uid, (int) gid)) {
		RETURN_THROWS();
	}
}

/* IndexBuckets read */
PHP_METHOD(raidkon_ufsr_index_buckets, readAt)
{
	zval *image_zv, *clusters_zv;
	zend_long index_page_offset, bucket_index;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_bucket_entry_t bucket;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(index_page_offset)
		Z_PARAM_LONG(bucket_index)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_buckets_read_at(img, &clusters, (uint64_t) index_page_offset, (int) bucket_index, &bucket)) {
		RETURN_THROWS();
	}
	array_init(return_value);
	add_assoc_long(return_value, "hash", (zend_long) bucket.hash);
	add_assoc_long(return_value, "record_offset", (zend_long) bucket.record_offset);
}

PHP_METHOD(raidkon_ufsr_index_buckets, readAll)
{
	zval *image_zv, *clusters_zv;
	zend_long index_page_offset, count;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_bucket_entry_t *buckets;
	int i;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(index_page_offset)
		Z_PARAM_LONG(count)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (count <= 0) {
		array_init(return_value);

		return;
	}
	buckets = ecalloc((size_t) count, sizeof(raidkon_ufsr_bucket_entry_t));
	if (!raidkon_ufsr_buckets_read_all(img, &clusters, (uint64_t) index_page_offset, (int) count, buckets)) {
		efree(buckets);
		RETURN_THROWS();
	}
	array_init(return_value);
	for (i = 0; i < (int) count; i++) {
		zval bucket;
		array_init(&bucket);
		add_assoc_long(&bucket, "hash", (zend_long) buckets[i].hash);
		add_assoc_long(&bucket, "record_offset", (zend_long) buckets[i].record_offset);
		add_next_index_zval(return_value, &bucket);
	}
	efree(buckets);
}

PHP_METHOD(raidkon_ufsr_index_buckets, firstRegionBytes)
{
	zval *page_zv;
	zend_long content_size;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(page_zv)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_read_obj_long(page_zv, "contentSize", &content_size)) {
		RETURN_THROWS();
	}
	RETURN_LONG(content_size - RAIDKON_UFSR_INDEX_HEADER_SIZE);
}

PHP_METHOD(raidkon_ufsr_index_buckets, dataByteOffset)
{
	zval *image_zv, *clusters_zv;
	zend_long index_page_offset, data_byte_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	int abs;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(index_page_offset)
		Z_PARAM_LONG(data_byte_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	abs = raidkon_ufsr_buckets_data_byte_offset(
		img, &clusters, (uint64_t) index_page_offset, (int) data_byte_offset
	);
	if (abs <= 0) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) abs);
}

PHP_METHOD(raidkon_ufsr_index_buckets, writeAll)
{
	zval *image_zv, *clusters_zv, *superblock_zv, *buckets_zv;
	zend_long index_page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	HashTable *ht;
	zval *bucket_zv;
	raidkon_ufsr_bucket_entry_t *buckets;
	int count = 0;
	int i = 0;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OBJECT_OF_CLASS(superblock_zv, raidkon_ufsr_superblock_ce)
		Z_PARAM_LONG(index_page_offset)
		Z_PARAM_ARRAY(buckets_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb)
		|| !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	ht = Z_ARRVAL_P(buckets_zv);
	count = (int) zend_hash_num_elements(ht);
	buckets = ecalloc((size_t) count, sizeof(raidkon_ufsr_bucket_entry_t));
	ZEND_HASH_FOREACH_VAL(ht, bucket_zv) {
		zval *hash_zv, *offset_zv;

		if (Z_TYPE_P(bucket_zv) != IS_ARRAY || i >= count) {
			continue;
		}
		hash_zv = zend_hash_str_find(Z_ARRVAL_P(bucket_zv), "hash", sizeof("hash") - 1);
		offset_zv = zend_hash_str_find(Z_ARRVAL_P(bucket_zv), "record_offset", sizeof("record_offset") - 1);
		if (!hash_zv || !offset_zv) {
			continue;
		}
		buckets[i].hash = (uint64_t) zval_get_long(hash_zv);
		buckets[i].record_offset = (uint64_t) zval_get_long(offset_zv);
		i++;
	} ZEND_HASH_FOREACH_END();
	if (!raidkon_ufsr_buckets_write_all(img, &clusters, &sb, (uint64_t) index_page_offset, buckets, i)) {
		efree(buckets);
		RETURN_THROWS();
	}
	efree(buckets);
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

PHP_METHOD(raidkon_ufsr_index_buckets, writeChainSequential)
{
	zval *image_zv, *clusters_zv;
	zend_long page_type, cluster_type, cursor;
	zend_string *first_page_prefix, *blob;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	uint64_t start, end;

	ZEND_PARSE_PARAMETERS_START(7, 7)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(cursor)
		Z_PARAM_STR(first_page_prefix)
		Z_PARAM_STR(blob)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_buckets_write_chain_sequential(
		img, &clusters, (int) page_type, (int) cluster_type, (uint64_t) cursor,
		ZSTR_VAL(first_page_prefix), ZSTR_LEN(first_page_prefix),
		ZSTR_VAL(blob), ZSTR_LEN(blob), &start, &end
	)) {
		RETURN_THROWS();
	}
	array_init(return_value);
	add_index_long(return_value, 0, (zend_long) start);
	add_index_long(return_value, 1, (zend_long) end);
}

PHP_METHOD(raidkon_ufsr_index_buckets, planRecordChunks)
{
	zval *clusters_zv, *records_zv;
	zend_long page_type, cluster_type;
	zend_string *first_page_prefix;
	raidkon_ufsr_clusters_t clusters;
	char **records = NULL;
	int *record_lens = NULL;
	int record_count = 0;
	raidkon_ufsr_blob_chunks_t chunks;
	zval *record_zv;
	int i;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_STR(first_page_prefix)
		Z_PARAM_ARRAY(records_zv)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	record_count = (int) zend_hash_num_elements(Z_ARRVAL_P(records_zv));
	records = ecalloc((size_t) record_count, sizeof(char *));
	record_lens = ecalloc((size_t) record_count, sizeof(int));
	i = 0;
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(records_zv), record_zv) {
		if (Z_TYPE_P(record_zv) != IS_STRING) {
			continue;
		}
		records[i] = ZSTR_VAL(Z_STR_P(record_zv));
		record_lens[i] = (int) ZSTR_LEN(Z_STR_P(record_zv));
		i++;
	} ZEND_HASH_FOREACH_END();
	record_count = i;
	if (!raidkon_ufsr_buckets_plan_record_chunks(
		&clusters, (int) page_type, (int) cluster_type,
		ZSTR_VAL(first_page_prefix), ZSTR_LEN(first_page_prefix),
		records, record_count, record_lens, &chunks
	)) {
		efree(records);
		efree(record_lens);
		RETURN_THROWS();
	}
	array_init(return_value);
	for (i = 0; i < chunks.count; i++) {
		add_next_index_stringl(return_value, chunks.chunks[i], chunks.lens[i]);
	}
	raidkon_ufsr_blob_chunks_free(&chunks);
	efree(records);
	efree(record_lens);
}

PHP_METHOD(raidkon_ufsr_index_buckets, packedChainChildrenEndOffset)
{
	zval *clusters_zv, *record_chunks_zv;
	zend_long page_type, cluster_type, page_offset, first_page_prefix_len;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_blob_chunks_t chunks = {NULL, NULL, 0};
	zval *chunk_zv;
	int i = 0;

	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(page_offset)
		Z_PARAM_LONG(first_page_prefix_len)
		Z_PARAM_ARRAY(record_chunks_zv)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	chunks.count = (int) zend_hash_num_elements(Z_ARRVAL_P(record_chunks_zv));
	chunks.chunks = ecalloc((size_t) chunks.count, sizeof(char *));
	chunks.lens = ecalloc((size_t) chunks.count, sizeof(size_t));
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(record_chunks_zv), chunk_zv) {
		zend_string *chunk_str;

		if (Z_TYPE_P(chunk_zv) != IS_STRING) {
			continue;
		}
		chunk_str = Z_STR_P(chunk_zv);
		chunks.chunks[i] = emalloc(ZSTR_LEN(chunk_str) + 1);
		memcpy(chunks.chunks[i], ZSTR_VAL(chunk_str), ZSTR_LEN(chunk_str));
		chunks.chunks[i][ZSTR_LEN(chunk_str)] = '\0';
		chunks.lens[i] = ZSTR_LEN(chunk_str);
		i++;
	} ZEND_HASH_FOREACH_END();
	chunks.count = i;
	{
		uint64_t end_offset = raidkon_ufsr_buckets_packed_chain_children_end_offset(
			&clusters, (int) page_type, (int) cluster_type, (uint64_t) page_offset,
			(int) first_page_prefix_len, &chunks
		);

		raidkon_ufsr_blob_chunks_free(&chunks);
		RETURN_LONG((zend_long) end_offset);
	}
}

PHP_METHOD(raidkon_ufsr_index_buckets, writeRecordChainSequential)
{
	zval *image_zv, *clusters_zv, *records_zv;
	zend_long page_type, cluster_type, cursor;
	zend_string *first_page_prefix;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	char **records = NULL;
	int *record_lens = NULL;
	int record_count = 0;
	zval *record_zv;
	int i = 0;
	uint64_t start, end;

	ZEND_PARSE_PARAMETERS_START(7, 7)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(cursor)
		Z_PARAM_STR(first_page_prefix)
		Z_PARAM_ARRAY(records_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	record_count = (int) zend_hash_num_elements(Z_ARRVAL_P(records_zv));
	records = ecalloc((size_t) record_count, sizeof(char *));
	record_lens = ecalloc((size_t) record_count, sizeof(int));
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(records_zv), record_zv) {
		if (Z_TYPE_P(record_zv) != IS_STRING) {
			continue;
		}
		records[i] = ZSTR_VAL(Z_STR_P(record_zv));
		record_lens[i] = (int) ZSTR_LEN(Z_STR_P(record_zv));
		i++;
	} ZEND_HASH_FOREACH_END();
	record_count = i;
	if (!raidkon_ufsr_buckets_write_record_chain_sequential(
		img, &clusters, (int) page_type, (int) cluster_type, (uint64_t) cursor,
		ZSTR_VAL(first_page_prefix), ZSTR_LEN(first_page_prefix),
		records, record_count, record_lens, &start, &end
	)) {
		efree(records);
		efree(record_lens);
		RETURN_THROWS();
	}
	efree(records);
	efree(record_lens);
	array_init(return_value);
	add_index_long(return_value, 0, (zend_long) start);
	add_index_long(return_value, 1, (zend_long) end);
}

PHP_METHOD(raidkon_ufsr_index_buckets, sequentialPageCount)
{
	zval *clusters_zv;
	zend_long page_type, cluster_type, first_page_prefix_len, blob_len;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(first_page_prefix_len)
		Z_PARAM_LONG(blob_len)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG(raidkon_ufsr_buckets_sequential_page_count(
		&clusters, (int) page_type, (int) cluster_type, (int) first_page_prefix_len, (int) blob_len
	));
}

/* ResolvedEntry */
PHP_METHOD(raidkon_ufsr_resolved_entry, __construct)
{
	zend_string *internal_path;
	zend_long type, mode, uid, gid, atime, mtime, ctime, size, content_offset, parent_page_offset, child_offset;
	zend_string *symlink_target = NULL;

	ZEND_PARSE_PARAMETERS_START(12, 13)
		Z_PARAM_STR(internal_path)
		Z_PARAM_LONG(type)
		Z_PARAM_LONG(mode)
		Z_PARAM_LONG(uid)
		Z_PARAM_LONG(gid)
		Z_PARAM_LONG(atime)
		Z_PARAM_LONG(mtime)
		Z_PARAM_LONG(ctime)
		Z_PARAM_LONG(size)
		Z_PARAM_LONG(content_offset)
		Z_PARAM_LONG(parent_page_offset)
		Z_PARAM_LONG(child_offset)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(symlink_target)
	ZEND_PARSE_PARAMETERS_END();

	zend_update_property_str(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "internalPath", sizeof("internalPath") - 1, internal_path);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "type", sizeof("type") - 1, type);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "mode", sizeof("mode") - 1, mode);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "uid", sizeof("uid") - 1, uid);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "gid", sizeof("gid") - 1, gid);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "atime", sizeof("atime") - 1, atime);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "mtime", sizeof("mtime") - 1, mtime);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "ctime", sizeof("ctime") - 1, ctime);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "size", sizeof("size") - 1, size);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "contentOffset", sizeof("contentOffset") - 1, content_offset);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "parentPageOffset", sizeof("parentPageOffset") - 1, parent_page_offset);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "childOffset", sizeof("childOffset") - 1, child_offset);
	if (symlink_target) {
		zend_update_property_str(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "symlinkTarget", sizeof("symlinkTarget") - 1, symlink_target);
	} else {
		zend_update_property_null(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(getThis()), "symlinkTarget", sizeof("symlinkTarget") - 1);
	}
}

PHP_METHOD(raidkon_ufsr_resolved_entry, isDir)
{
	zval *zv = getThis();
	zend_long type;

	if (!raidkon_ufsr_read_obj_long(zv, "type", &type)) {
		RETURN_FALSE;
	}
	RETURN_BOOL(type == RAIDKON_UFSR_CHILD_TYPE_DIR);
}

PHP_METHOD(raidkon_ufsr_resolved_entry, isFile)
{
	zval *zv = getThis();
	zend_long type;

	if (!raidkon_ufsr_read_obj_long(zv, "type", &type)) {
		RETURN_FALSE;
	}
	RETURN_BOOL(type == RAIDKON_UFSR_CHILD_TYPE_FILE);
}

PHP_METHOD(raidkon_ufsr_resolved_entry, isSymlink)
{
	zval *zv = getThis();
	zend_long type;

	if (!raidkon_ufsr_read_obj_long(zv, "type", &type)) {
		RETURN_FALSE;
	}
	RETURN_BOOL(type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK);
}

PHP_METHOD(raidkon_ufsr_resolved_entry, root)
{
	zend_long root_page_offset;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(root_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	{
		time_t now = time(NULL);

		object_init_ex(return_value, raidkon_ufsr_resolved_entry_ce);
		zend_update_property_stringl(
			raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value),
			"internalPath", sizeof("internalPath") - 1, "", 0
		);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "type", sizeof("type") - 1, RAIDKON_UFSR_CHILD_TYPE_DIR);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "mode", sizeof("mode") - 1, 0755);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "uid", sizeof("uid") - 1, 0);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "gid", sizeof("gid") - 1, 0);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "atime", sizeof("atime") - 1, (zend_long) now);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "mtime", sizeof("mtime") - 1, (zend_long) now);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "ctime", sizeof("ctime") - 1, (zend_long) now);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "size", sizeof("size") - 1, 0);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "contentOffset", sizeof("contentOffset") - 1, root_page_offset);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "parentPageOffset", sizeof("parentPageOffset") - 1, root_page_offset);
		zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "childOffset", sizeof("childOffset") - 1, 0);
		zend_update_property_null(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(return_value), "symlinkTarget", sizeof("symlinkTarget") - 1);
	}
}

PHP_METHOD(raidkon_ufsr_resolved_entry, fromChild)
{
	zend_string *internal_path;
	zval *child_zv;
	zend_long parent_page_offset;
	zend_long offset, type, mode, uid, gid, atime, last_update_at, ctime, size, content_offset;
	zend_string *name = NULL;
	raidkon_ufsr_resolved_entry_t entry;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_STR(internal_path)
		Z_PARAM_ZVAL(child_zv)
		Z_PARAM_LONG(parent_page_offset)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_read_obj_long(child_zv, "offset", &offset)
		|| !raidkon_ufsr_read_obj_long(child_zv, "type", &type)
		|| !raidkon_ufsr_read_obj_long(child_zv, "mode", &mode)
		|| !raidkon_ufsr_read_obj_long(child_zv, "uid", &uid)
		|| !raidkon_ufsr_read_obj_long(child_zv, "gid", &gid)
		|| !raidkon_ufsr_read_obj_long(child_zv, "atime", &atime)
		|| !raidkon_ufsr_read_obj_long(child_zv, "lastUpdateAt", &last_update_at)
		|| !raidkon_ufsr_read_obj_long(child_zv, "ctime", &ctime)
		|| !raidkon_ufsr_read_obj_long(child_zv, "size", &size)
		|| !raidkon_ufsr_read_obj_long(child_zv, "contentOffset", &content_offset)
		|| !raidkon_ufsr_read_obj_str(child_zv, "name", &name)) {
		if (name) {
			zend_string_release(name);
		}
		RETURN_THROWS();
	}
	entry.internal_path = zend_string_copy(internal_path);
	entry.type = (int) type;
	entry.mode = (uint32_t) mode;
	entry.uid = (uint16_t) uid;
	entry.gid = (uint16_t) gid;
	entry.atime = (uint32_t) atime;
	entry.mtime = (uint32_t) last_update_at;
	entry.ctime = (uint32_t) ctime;
	entry.size = (uint64_t) size;
	entry.content_offset = (uint64_t) content_offset;
	entry.parent_page_offset = (uint64_t) parent_page_offset;
	entry.child_offset = (int) offset;
	entry.symlink_target = NULL;
	raidkon_ufsr_bindings_resolved_to_zval(&entry, return_value);
	raidkon_ufsr_resolved_entry_free(&entry);
	zend_string_release(name);
}

static const zend_function_entry raidkon_ufsr_directory_writer_methods[] = {
	ZEND_ME(raidkon_ufsr_directory_writer, endOffsetFieldAbs, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_writer, reserveChild, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_writer, ensureChildrenCapacity, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_writer, childrenPhysicalEnd, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_writer, writeBytes, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_writer, listActiveChildNames, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_writer, parentPageForInternal, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_directory_reader_methods[] = {
	ZEND_ME(raidkon_ufsr_directory_reader, readHeader, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_reader, findChild, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_directory_reader, eachChild, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_index_reader_methods[] = {
	ZEND_ME(raidkon_ufsr_index_reader, readHeader, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_reader, findRecordOffset, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_reader, readRecord, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_index_writer_methods[] = {
	ZEND_ME(raidkon_ufsr_index_writer, allocateRecord, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_writer, writeRecord, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_writer, insert, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_writer, remove, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_payload_writer_methods[] = {
	ZEND_ME(raidkon_ufsr_payload_writer, planChain, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_payload_writer, allocateAndWrite, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_payload_writer, rewriteExisting, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_payload_writer, canWriteInPlace, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_payload_writer, writeInPlace, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_path_resolver_methods[] = {
	ZEND_ME(raidkon_ufsr_path_resolver, resolve, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_child_record_methods[] = {
	ZEND_ME(raidkon_ufsr_child_record, read, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_child_record, sizeBytes, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_child_record, encode, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_child_record, patchPayloadMeta, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_child_record, patchDeleted, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_child_record, patchTimes, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_child_record, patchModeOwner, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_index_buckets_methods[] = {
	ZEND_ME(raidkon_ufsr_index_buckets, readAt, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, readAll, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, firstRegionBytes, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, dataByteOffset, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, writeAll, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, writeChainSequential, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, planRecordChunks, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, packedChainChildrenEndOffset, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, writeRecordChainSequential, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_index_buckets, sequentialPageCount, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_resolved_entry_methods[] = {
	ZEND_ME(raidkon_ufsr_resolved_entry, __construct, arginfo_raidkon_ufsr_none, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_resolved_entry, isDir, arginfo_raidkon_ufsr_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_resolved_entry, isFile, arginfo_raidkon_ufsr_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_resolved_entry, isSymlink, arginfo_raidkon_ufsr_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_resolved_entry, root, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_resolved_entry, fromChild, arginfo_raidkon_ufsr_mixed, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_writer_classes(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ChildRecord", raidkon_ufsr_child_record_methods);
	raidkon_ufsr_child_record_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "DirectoryWriter", raidkon_ufsr_directory_writer_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "IndexWriter", raidkon_ufsr_index_writer_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PayloadWriter", raidkon_ufsr_payload_writer_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "DirectoryReader", raidkon_ufsr_directory_reader_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "IndexBuckets", raidkon_ufsr_index_buckets_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "IndexReader", raidkon_ufsr_index_reader_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PathResolver", raidkon_ufsr_path_resolver_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ResolvedEntry", raidkon_ufsr_resolved_entry_methods);
	raidkon_ufsr_resolved_entry_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_string(
		raidkon_ufsr_resolved_entry_ce, "internalPath", sizeof("internalPath") - 1, "", ZEND_ACC_PUBLIC
	);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "type", sizeof("type") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "mode", sizeof("mode") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "uid", sizeof("uid") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "gid", sizeof("gid") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "atime", sizeof("atime") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "mtime", sizeof("mtime") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "ctime", sizeof("ctime") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "size", sizeof("size") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "contentOffset", sizeof("contentOffset") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "parentPageOffset", sizeof("parentPageOffset") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_long(raidkon_ufsr_resolved_entry_ce, "childOffset", sizeof("childOffset") - 1, 0, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_resolved_entry_ce, "symlinkTarget", sizeof("symlinkTarget") - 1, ZEND_ACC_PUBLIC);
}
