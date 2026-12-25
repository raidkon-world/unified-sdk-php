#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "ufsr_bindings_helpers.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include <fcntl.h>
#include <string.h>

zend_class_entry *raidkon_ufsr_pack_session_ce;
zend_class_entry *raidkon_ufsr_payload_plan_ce;
zend_class_entry *raidkon_ufsr_page_view_ce;
zend_class_entry *raidkon_ufsr_directory_header_ce;
zend_class_entry *raidkon_ufsr_child_record_ce;
zend_class_entry *raidkon_ufsr_resolved_entry_ce;
zend_class_entry *raidkon_ufsr_index_header_ce;
zend_class_entry *raidkon_ufsr_index_record_ce;

static int raidkon_ufsr_pack_session_str_compare(Bucket *a, Bucket *b)
{
	return zend_compare(&a->val, &b->val);
}

typedef struct {
	zend_string *internal;
	zend_string *data;
} raidkon_ufsr_pack_session_flush_item_t;

int raidkon_ufsr_pack_session_staged_path_compare(const void *a, const void *b)
{
	const raidkon_ufsr_pack_session_flush_item_t *ia = (const raidkon_ufsr_pack_session_flush_item_t *) a;
	const raidkon_ufsr_pack_session_flush_item_t *ib = (const raidkon_ufsr_pack_session_flush_item_t *) b;

	/* zend_string_case_compare не существует в публичном API PHP 8.x —
	 * используем побайтовое сравнение (детерминированный порядок упаковки). */
	return zend_binary_strcmp(
		ZSTR_VAL(ia->internal), ZSTR_LEN(ia->internal),
		ZSTR_VAL(ib->internal), ZSTR_LEN(ib->internal)
	);
}

static zend_object_handlers raidkon_ufsr_pack_session_handlers;

static inline raidkon_ufsr_pack_session_object *raidkon_ufsr_pack_session_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_pack_session_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_pack_session_object, std));
}

raidkon_ufsr_image_object *raidkon_ufsr_bindings_image(zval *zv)
{
	return raidkon_ufsr_image_from_zval(zv);
}

bool raidkon_ufsr_bindings_clusters(zval *zv, raidkon_ufsr_clusters_t *out)
{
	return raidkon_ufsr_zval_to_clusters(zv, out);
}

bool raidkon_ufsr_bindings_superblock(zval *zv, raidkon_ufsr_superblock_t *out)
{
	return raidkon_ufsr_zval_to_superblock(zv, out);
}

zval *raidkon_ufsr_bindings_page_view_to_zval(const raidkon_ufsr_page_view_t *page, zval *out)
{
	object_init_ex(out, raidkon_ufsr_page_view_ce);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "pageOffset", sizeof("pageOffset") - 1, (zend_long) page->page_offset);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "pageType", sizeof("pageType") - 1, page->page_type);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "clusterType", sizeof("clusterType") - 1, page->cluster_type);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "pageSizeBytes", sizeof("pageSizeBytes") - 1, page->page_size_bytes);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "contentOffset", sizeof("contentOffset") - 1, page->content_offset);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "contentSize", sizeof("contentSize") - 1, page->content_size);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "nextOffset", sizeof("nextOffset") - 1, (zend_long) page->next_offset);
	zend_update_property_bool(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "isContinuation", sizeof("isContinuation") - 1, page->is_continuation);
	zend_update_property_long(raidkon_ufsr_page_view_ce, Z_OBJ_P(out), "chainStartOffset", sizeof("chainStartOffset") - 1, (zend_long) page->chain_start_offset);

	return out;
}

zval *raidkon_ufsr_bindings_child_to_zval(const raidkon_ufsr_child_record_t *child, zval *out)
{
	object_init_ex(out, raidkon_ufsr_child_record_ce);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "offset", sizeof("offset") - 1, child->offset);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "type", sizeof("type") - 1, child->type);
	zend_update_property_bool(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "deleted", sizeof("deleted") - 1, child->deleted);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "createAt", sizeof("createAt") - 1, child->create_at);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "lastUpdateAt", sizeof("lastUpdateAt") - 1, child->last_update_at);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "atime", sizeof("atime") - 1, child->atime);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "ctime", sizeof("ctime") - 1, child->ctime);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "mode", sizeof("mode") - 1, child->mode);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "uid", sizeof("uid") - 1, child->uid);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "gid", sizeof("gid") - 1, child->gid);
	zend_update_property_str(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "name", sizeof("name") - 1, child->name);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "size", sizeof("size") - 1, (zend_long) child->size);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "clusterType", sizeof("clusterType") - 1, child->cluster_type);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "pages", sizeof("pages") - 1, child->pages);
	zend_update_property_long(raidkon_ufsr_child_record_ce, Z_OBJ_P(out), "contentOffset", sizeof("contentOffset") - 1, (zend_long) child->content_offset);

	return out;
}

zval *raidkon_ufsr_bindings_resolved_to_zval(const raidkon_ufsr_resolved_entry_t *entry, zval *out)
{
	object_init_ex(out, raidkon_ufsr_resolved_entry_ce);
	zend_update_property_str(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "internalPath", sizeof("internalPath") - 1, entry->internal_path);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "type", sizeof("type") - 1, entry->type);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "mode", sizeof("mode") - 1, entry->mode);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "uid", sizeof("uid") - 1, entry->uid);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "gid", sizeof("gid") - 1, entry->gid);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "atime", sizeof("atime") - 1, entry->atime);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "mtime", sizeof("mtime") - 1, entry->mtime);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "ctime", sizeof("ctime") - 1, entry->ctime);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "size", sizeof("size") - 1, (zend_long) entry->size);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "contentOffset", sizeof("contentOffset") - 1, (zend_long) entry->content_offset);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "parentPageOffset", sizeof("parentPageOffset") - 1, (zend_long) entry->parent_page_offset);
	zend_update_property_long(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "childOffset", sizeof("childOffset") - 1, entry->child_offset);
	if (entry->symlink_target) {
		zend_update_property_str(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "symlinkTarget", sizeof("symlinkTarget") - 1, entry->symlink_target);
	} else {
		zend_update_property_null(raidkon_ufsr_resolved_entry_ce, Z_OBJ_P(out), "symlinkTarget", sizeof("symlinkTarget") - 1);
	}

	return out;
}

zval *raidkon_ufsr_bindings_payload_plan_to_zval(const raidkon_ufsr_payload_plan_t *plan, int page_type, zval *out)
{
	zval offsets;

	array_init(&offsets);
	for (int i = 0; i < plan->page_offset_count; i++) {
		add_next_index_long(&offsets, plan->page_offsets[i]);
	}
	object_init_ex(out, raidkon_ufsr_payload_plan_ce);
	zend_update_property_long(raidkon_ufsr_payload_plan_ce, Z_OBJ_P(out), "clusterType", sizeof("clusterType") - 1, plan->cluster_type);
	zend_update_property_long(raidkon_ufsr_payload_plan_ce, Z_OBJ_P(out), "pageType", sizeof("pageType") - 1, page_type);
	zend_update_property_long(raidkon_ufsr_payload_plan_ce, Z_OBJ_P(out), "pages", sizeof("pages") - 1, plan->pages);
	zend_update_property_long(raidkon_ufsr_payload_plan_ce, Z_OBJ_P(out), "totalBytes", sizeof("totalBytes") - 1, plan->total_bytes);
	zend_update_property(raidkon_ufsr_payload_plan_ce, Z_OBJ_P(out), "pageOffsets", sizeof("pageOffsets") - 1, &offsets);
	zval_ptr_dtor(&offsets);

	return out;
}

zval *raidkon_ufsr_bindings_directory_header_to_zval(const raidkon_ufsr_directory_header_t *hdr, zval *out)
{
	object_init_ex(out, raidkon_ufsr_directory_header_ce);
	zend_update_property_str(raidkon_ufsr_directory_header_ce, Z_OBJ_P(out), "parentPath", sizeof("parentPath") - 1, hdr->parent_path);
	zend_update_property_long(raidkon_ufsr_directory_header_ce, Z_OBJ_P(out), "endOffset", sizeof("endOffset") - 1, (zend_long) hdr->end_offset);
	zend_update_property_long(raidkon_ufsr_directory_header_ce, Z_OBJ_P(out), "childrenStart", sizeof("childrenStart") - 1, hdr->children_start);

	return out;
}

zval *raidkon_ufsr_bindings_index_header_to_zval(const raidkon_ufsr_index_header_t *hdr, zval *out)
{
	object_init_ex(out, raidkon_ufsr_index_header_ce);
	zend_update_property_long(raidkon_ufsr_index_header_ce, Z_OBJ_P(out), "typeIndex", sizeof("typeIndex") - 1, hdr->type_index);
	zend_update_property_long(raidkon_ufsr_index_header_ce, Z_OBJ_P(out), "pathHashSeed", sizeof("pathHashSeed") - 1, (zend_long) hdr->path_hash_seed);
	zend_update_property_long(raidkon_ufsr_index_header_ce, Z_OBJ_P(out), "bucketCount", sizeof("bucketCount") - 1, (zend_long) hdr->bucket_count);
	zend_update_property_long(raidkon_ufsr_index_header_ce, Z_OBJ_P(out), "minHash", sizeof("minHash") - 1, (zend_long) hdr->min_hash);
	zend_update_property_long(raidkon_ufsr_index_header_ce, Z_OBJ_P(out), "maxHash", sizeof("maxHash") - 1, (zend_long) hdr->max_hash);
	zend_update_property_long(raidkon_ufsr_index_header_ce, Z_OBJ_P(out), "bucketTableOffset", sizeof("bucketTableOffset") - 1, hdr->bucket_table_offset);

	return out;
}

zval *raidkon_ufsr_bindings_index_record_to_zval(const raidkon_ufsr_index_record_t *rec, zval *out)
{
	object_init_ex(out, raidkon_ufsr_index_record_ce);
	zend_update_property_long(raidkon_ufsr_index_record_ce, Z_OBJ_P(out), "offset", sizeof("offset") - 1, rec->offset);
	zend_update_property_long(raidkon_ufsr_index_record_ce, Z_OBJ_P(out), "hash", sizeof("hash") - 1, (zend_long) rec->hash);
	zend_update_property_str(raidkon_ufsr_index_record_ce, Z_OBJ_P(out), "path", sizeof("path") - 1, rec->path);
	zend_update_property_long(raidkon_ufsr_index_record_ce, Z_OBJ_P(out), "parentOffset", sizeof("parentOffset") - 1, (zend_long) rec->parent_offset);
	zend_update_property_long(raidkon_ufsr_index_record_ce, Z_OBJ_P(out), "innerParentOffset", sizeof("innerParentOffset") - 1, (zend_long) rec->inner_parent_offset);
	zend_update_property_long(raidkon_ufsr_index_record_ce, Z_OBJ_P(out), "contentOffset", sizeof("contentOffset") - 1, (zend_long) rec->content_offset);

	return out;
}

/* --- Constants --- */
static void raidkon_ufsr_register_constants_class(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Constants", NULL);
	zend_class_entry *constants_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_class_constant_stringl(constants_ce, "MAGIC", sizeof("MAGIC") - 1, RAIDKON_UFSR_MAGIC, sizeof(RAIDKON_UFSR_MAGIC) - 1);
	zend_declare_class_constant_long(constants_ce, "FORMAT_VERSION", sizeof("FORMAT_VERSION") - 1, RAIDKON_UFSR_FORMAT_VERSION);
	zend_declare_class_constant_long(constants_ce, "SUPERBLOCK_SIZE", sizeof("SUPERBLOCK_SIZE") - 1, RAIDKON_UFSR_SUPERBLOCK_SIZE);
	zend_declare_class_constant_long(constants_ce, "CLUSTERS_OFFSET", sizeof("CLUSTERS_OFFSET") - 1, RAIDKON_UFSR_CLUSTERS_OFFSET);
	zend_declare_class_constant_long(constants_ce, "FREE_LIST_REGION_SIZE", sizeof("FREE_LIST_REGION_SIZE") - 1, RAIDKON_UFSR_FREE_LIST_REGION_SIZE);
	zend_declare_class_constant_stringl(constants_ce, "PACK_MOUNT", sizeof("PACK_MOUNT") - 1, RAIDKON_UFSR_PACK_MOUNT, sizeof(RAIDKON_UFSR_PACK_MOUNT) - 1);
	zend_declare_class_constant_stringl(constants_ce, "DEFAULT_CLUSTERS", sizeof("DEFAULT_CLUSTERS") - 1, RAIDKON_UFSR_DEFAULT_CLUSTERS, sizeof(RAIDKON_UFSR_DEFAULT_CLUSTERS) - 1);
	zend_declare_class_constant_long(constants_ce, "PAGE_TYPE_DIR", sizeof("PAGE_TYPE_DIR") - 1, RAIDKON_UFSR_PAGE_TYPE_DIR);
	zend_declare_class_constant_long(constants_ce, "PAGE_TYPE_FILE", sizeof("PAGE_TYPE_FILE") - 1, RAIDKON_UFSR_PAGE_TYPE_FILE);
	zend_declare_class_constant_long(constants_ce, "PAGE_TYPE_SYMLINK", sizeof("PAGE_TYPE_SYMLINK") - 1, RAIDKON_UFSR_PAGE_TYPE_SYMLINK);
	zend_declare_class_constant_long(constants_ce, "CHILD_TYPE_DIR", sizeof("CHILD_TYPE_DIR") - 1, RAIDKON_UFSR_CHILD_TYPE_DIR);
	zend_declare_class_constant_long(constants_ce, "CHILD_TYPE_FILE", sizeof("CHILD_TYPE_FILE") - 1, RAIDKON_UFSR_CHILD_TYPE_FILE);
	zend_declare_class_constant_long(constants_ce, "CHILD_TYPE_SYMLINK", sizeof("CHILD_TYPE_SYMLINK") - 1, RAIDKON_UFSR_CHILD_TYPE_SYMLINK);
	zend_declare_class_constant_long(constants_ce, "TYPE_INDEX_SORTED_HASH", sizeof("TYPE_INDEX_SORTED_HASH") - 1, RAIDKON_UFSR_TYPE_INDEX_SORTED_HASH);
	zend_declare_class_constant_long(constants_ce, "BUCKET_SIZE", sizeof("BUCKET_SIZE") - 1, RAIDKON_UFSR_BUCKET_SIZE);
	zend_declare_class_constant_long(constants_ce, "FREE_RANGE_SIZE", sizeof("FREE_RANGE_SIZE") - 1, RAIDKON_UFSR_FREE_RANGE_SIZE);
	zend_declare_class_constant_long(constants_ce, "INDEX_HEADER_SIZE", sizeof("INDEX_HEADER_SIZE") - 1, RAIDKON_UFSR_INDEX_HEADER_SIZE);
	zend_declare_class_constant_long(constants_ce, "CHILD_FIXED_SIZE", sizeof("CHILD_FIXED_SIZE") - 1, RAIDKON_UFSR_CHILD_FIXED_SIZE);
}

/* --- Wire (extended) --- */
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_u8, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, u8)
{
	zend_string *bytes;
	zend_long offset;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(bytes)
		Z_PARAM_LONG(offset)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG(raidkon_ufsr_wire_u8(ZSTR_VAL(bytes), ZSTR_LEN(bytes), (int) offset));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_u16le, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, u16le)
{
	zend_string *bytes;
	zend_long offset;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(bytes)
		Z_PARAM_LONG(offset)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG(raidkon_ufsr_wire_u16le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), (int) offset));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_u32le, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, u32le)
{
	zend_string *bytes;
	zend_long offset;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(bytes)
		Z_PARAM_LONG(offset)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG(raidkon_ufsr_wire_u32le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), (int) offset));
}

PHP_METHOD(raidkon_ufsr_wire, u64le)
{
	zend_string *bytes;
	zend_long offset;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(bytes)
		Z_PARAM_LONG(offset)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG((zend_long) raidkon_ufsr_wire_u64le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), (int) offset));
}

PHP_METHOD(raidkon_ufsr_wire, packU64le)
{
	zend_long value;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(value)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_STR(raidkon_ufsr_wire_pack_u64le((uint64_t) value));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_pack_u8, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, packU8)
{
	zend_long value;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(value)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_STR(raidkon_ufsr_wire_pack_u8((int) value));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_pack_u16le, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, packU16le)
{
	zend_long value;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(value)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_STR(raidkon_ufsr_wire_pack_u16le((int) value));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_pack_u32le, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, packU32le)
{
	zend_long value;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(value)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_STR(raidkon_ufsr_wire_pack_u32le((int) value));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_pack_u, 0, 2, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, bits, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, packU)
{
	zend_long bits, value;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(bits)
		Z_PARAM_LONG(value)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_STR(raidkon_ufsr_wire_pack_u((int) bits, (int) value));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_u_le, 0, 3, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bits, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_wire, uLe)
{
	zend_string *bytes;
	zend_long offset, bits;
	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_STR(bytes)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(bits)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG(raidkon_ufsr_wire_u_le(ZSTR_VAL(bytes), ZSTR_LEN(bytes), (int) offset, (int) bits));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_u64le, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_wire_pack_u64le, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()

static const zend_function_entry raidkon_ufsr_wire_methods[] = {
	ZEND_ME(raidkon_ufsr_wire, u8, arginfo_ufsr_wire_u8, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, u16le, arginfo_ufsr_wire_u16le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, u32le, arginfo_ufsr_wire_u32le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, u64le, arginfo_ufsr_wire_u64le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, packU8, arginfo_ufsr_wire_pack_u8, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, packU16le, arginfo_ufsr_wire_pack_u16le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, packU32le, arginfo_ufsr_wire_pack_u32le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, packU64le, arginfo_ufsr_wire_pack_u64le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, packU, arginfo_ufsr_wire_pack_u, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, uLe, arginfo_ufsr_wire_u_le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- Superblock --- */
ZEND_BEGIN_ARG_INFO_EX(arginfo_ufsr_superblock_construct, 0, 0, 6)
	ZEND_ARG_TYPE_INFO(0, rootPageOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, indexPageOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, clustersLength, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, freeDirsClusterOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, freeFilesClusterOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_superblock, __construct)
{
	zend_long root, index, clusters_len, free_dirs, free_files, size;
	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_LONG(root)
		Z_PARAM_LONG(index)
		Z_PARAM_LONG(clusters_len)
		Z_PARAM_LONG(free_dirs)
		Z_PARAM_LONG(free_files)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "rootPageOffset", sizeof("rootPageOffset") - 1, root);
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "indexPageOffset", sizeof("indexPageOffset") - 1, index);
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "clustersLength", sizeof("clustersLength") - 1, clusters_len);
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "freeDirsClusterOffset", sizeof("freeDirsClusterOffset") - 1, free_dirs);
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "freeFilesClusterOffset", sizeof("freeFilesClusterOffset") - 1, free_files);
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "size", sizeof("size") - 1, size);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_superblock_read, 0, 1, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_superblock, read)
{
	zval *image_zv;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_superblock_read(img, &sb)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_superblock_write, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_superblock, write)
{
	zval *image_zv;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(ZEND_THIS, &sb)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_superblock_write(img, &sb)) {
		RETURN_THROWS();
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_superblock_dataRegionStart, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_superblock, dataRegionStart)
{
	raidkon_ufsr_superblock_t sb;
	if (!raidkon_ufsr_bindings_superblock(ZEND_THIS, &sb)) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) raidkon_ufsr_superblock_data_region_start(&sb));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_superblock_withSize, 0, 1, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_superblock, withSize)
{
	zend_long size;
	raidkon_ufsr_superblock_t sb;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_superblock(ZEND_THIS, &sb)) {
		RETURN_THROWS();
	}
	sb.size = (uint64_t) size;
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_superblock_withIndexPageOffset, 0, 1, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_superblock, withIndexPageOffset)
{
	zend_long offset;
	raidkon_ufsr_superblock_t sb;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(offset)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_superblock(ZEND_THIS, &sb)) {
		RETURN_THROWS();
	}
	sb.index_page_offset = (uint64_t) offset;
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

static const zend_function_entry raidkon_ufsr_superblock_methods[] = {
	ZEND_ME(raidkon_ufsr_superblock, __construct, arginfo_ufsr_superblock_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_superblock, read, arginfo_ufsr_superblock_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_superblock, write, arginfo_ufsr_superblock_write, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_superblock, dataRegionStart, arginfo_ufsr_superblock_dataRegionStart, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_superblock, withSize, arginfo_ufsr_superblock_withSize, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_superblock, withIndexPageOffset, arginfo_ufsr_superblock_withIndexPageOffset, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ClustersBlock --- */
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_clusters_fromString, 0, 1, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_clusters, fromString)
{
	zend_string *raw;
	raidkon_ufsr_clusters_t clusters;

	memset(&clusters, 0, sizeof(clusters));
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_clusters_from_string(ZSTR_VAL(raw), ZSTR_LEN(raw), &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_clusters_to_zval(&clusters, return_value);
	raidkon_ufsr_clusters_free(&clusters);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_clusters_fromImage, 0, 2, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_clusters, fromImage)
{
	zval *image_zv, *sb_zv;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	memset(&clusters, 0, sizeof(clusters));
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(sb_zv, raidkon_ufsr_superblock_ce)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(sb_zv, &sb)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_clusters_from_image(img, &sb, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_clusters_to_zval(&clusters, return_value);
	raidkon_ufsr_clusters_free(&clusters);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_clusters_serialize, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_clusters, serialize)
{
	raidkon_ufsr_clusters_t clusters;
	zend_string *raw;
	if (!raidkon_ufsr_bindings_clusters(ZEND_THIS, &clusters)) {
		RETURN_THROWS();
	}
	raw = raidkon_ufsr_clusters_serialize(&clusters);
	raidkon_ufsr_clusters_free(&clusters);
	RETURN_STR(raw);
}

PHP_METHOD(raidkon_ufsr_clusters, dirTypeBytes)
{
	raidkon_ufsr_clusters_t clusters;
	if (!raidkon_ufsr_bindings_clusters(ZEND_THIS, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_clusters_free(&clusters);
	RETURN_LONG(raidkon_ufsr_clusters_dir_type_bytes(&clusters));
}

PHP_METHOD(raidkon_ufsr_clusters, fileTypeBytes)
{
	raidkon_ufsr_clusters_t clusters;
	if (!raidkon_ufsr_bindings_clusters(ZEND_THIS, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_clusters_free(&clusters);
	RETURN_LONG(raidkon_ufsr_clusters_file_type_bytes(&clusters));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_clusters_pageSizeBytes, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, pageType, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, clusterType, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_clusters, pageSizeBytes)
{
	zend_long page_type, cluster_type;
	raidkon_ufsr_clusters_t clusters;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(ZEND_THIS, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG(raidkon_ufsr_clusters_page_size_bytes(&clusters, (int) page_type, (int) cluster_type));
}

PHP_METHOD(raidkon_ufsr_clusters, pickDirCluster)
{
	zend_long need, header;
	raidkon_ufsr_clusters_t clusters;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(need)
		Z_PARAM_LONG(header)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(ZEND_THIS, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG(raidkon_ufsr_clusters_pick_dir_cluster(&clusters, (int) need, (int) header));
}

PHP_METHOD(raidkon_ufsr_clusters, pickFileCluster)
{
	zend_long payload, header;
	raidkon_ufsr_clusters_t clusters;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(payload)
		Z_PARAM_LONG(header)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(ZEND_THIS, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG(raidkon_ufsr_clusters_pick_file_cluster(&clusters, (int) payload, (int) header));
}

static const zend_function_entry raidkon_ufsr_clusters_methods[] = {
	ZEND_ME(raidkon_ufsr_clusters, fromString, arginfo_ufsr_clusters_fromString, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_clusters, fromImage, arginfo_ufsr_clusters_fromImage, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_clusters, serialize, arginfo_ufsr_clusters_serialize, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_clusters, dirTypeBytes, arginfo_ufsr_clusters_serialize, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_clusters, fileTypeBytes, arginfo_ufsr_clusters_serialize, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_clusters, pageSizeBytes, arginfo_ufsr_clusters_pageSizeBytes, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_clusters, pickDirCluster, arginfo_ufsr_clusters_pageSizeBytes, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_clusters, pickFileCluster, arginfo_ufsr_clusters_pageSizeBytes, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* part 3 follows */

#define UFSR_BIND_STATIC_STR(method, fn) \
PHP_METHOD(raidkon_ufsr_internal_path, method) { \
	zend_string *path, *out; \
	ZEND_PARSE_PARAMETERS_START(1, 1) Z_PARAM_STR(path) ZEND_PARSE_PARAMETERS_END(); \
	out = fn(path); \
	RETURN_STR(out); \
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_internal_norm, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_internal_path, norm)
{
	zend_string *path, *out;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_norm(path);
	RETURN_STR(out);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_internal_toInternal, 0, 2, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, mountPath, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, canonicalPath, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_internal_path, toInternal)
{
	zend_string *mount, *canonical, *out;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(mount)
		Z_PARAM_STR(canonical)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_to_internal(mount, canonical);
	if (!out) {
		RETURN_NULL();
	}
	RETURN_STR(out);
}

PHP_METHOD(raidkon_ufsr_internal_path, fromInternal)
{
	zend_string *mount, *internal, *out;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(mount)
		Z_PARAM_STR(internal)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_from_internal(mount, internal);
	RETURN_STR(out);
}

PHP_METHOD(raidkon_ufsr_internal_path, dirname)
{
	zend_string *path, *out;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_dirname(path);
	RETURN_STR(out);
}

PHP_METHOD(raidkon_ufsr_internal_path, basename)
{
	zend_string *path, *out;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_basename(path);
	RETURN_STR(out);
}

PHP_METHOD(raidkon_ufsr_internal_path, join)
{
	zend_string *parent, *name, *out;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(parent)
		Z_PARAM_STR(name)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_join(parent, name);
	RETURN_STR(out);
}

PHP_METHOD(raidkon_ufsr_internal_path, depth)
{
	zend_string *path;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG(raidkon_ufsr_internal_path_depth(path));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_internal_segments, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_TYPE_INFO(0, internal, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_internal_path, segments)
{
	zend_string *path;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	raidkon_ufsr_internal_path_segments(path, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_internal_fromPath, 0, 2, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, mountPath, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_internal_path, fromPath)
{
	zend_string *mount, *path, *out;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(mount)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	out = raidkon_ufsr_internal_path_from_path(mount, path);
	if (!out) {
		RETURN_NULL();
	}
	RETURN_STR(out);
}

static const zend_function_entry raidkon_ufsr_internal_path_methods[] = {
	ZEND_ME(raidkon_ufsr_internal_path, norm, arginfo_ufsr_internal_norm, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, toInternal, arginfo_ufsr_internal_toInternal, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, fromInternal, arginfo_ufsr_internal_norm, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, dirname, arginfo_ufsr_internal_norm, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, basename, arginfo_ufsr_internal_norm, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, join, arginfo_ufsr_internal_toInternal, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, depth, arginfo_ufsr_internal_norm, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, segments, arginfo_ufsr_internal_segments, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_internal_path, fromPath, arginfo_ufsr_internal_fromPath, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_path_hasher_hash, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, internalPath, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, seed, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_path_hasher, hash)
{
	zend_string *path;
	zend_long seed;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_LONG(seed)
	ZEND_PARSE_PARAMETERS_END();
	RETURN_LONG((zend_long) raidkon_ufsr_path_hash(path, (uint64_t) seed));
}

static const zend_function_entry raidkon_ufsr_path_hasher_methods[] = {
	ZEND_ME(raidkon_ufsr_path_hasher, hash, arginfo_ufsr_path_hasher_hash, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_page_read, 0, 3, raidkon\\unified\\fs\\provider\\ufsr\\PageView, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_TYPE_INFO(0, pageOffset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_page_layout, read)
{
	zval *image_zv, *clusters_zv;
	zend_long page_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_page_view_t page;
	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_LONG(page_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_page_read(img, &clusters, (uint64_t) page_offset, -1, -1, &page)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_bindings_page_view_to_zval(&page, return_value);
}

PHP_METHOD(raidkon_ufsr_page_layout, headerSize)
{
	zend_long page_type;
	zval *clusters_zv;
	bool continuation = 0;
	raidkon_ufsr_clusters_t clusters;
	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_LONG(page_type)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(continuation)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_LONG(raidkon_ufsr_page_header_size((int) page_type, &clusters, continuation));
}

PHP_METHOD(raidkon_ufsr_page_layout, encodeFirstPage)
{
	zend_long page_type, cluster_type, next;
	zend_string *content = NULL;
	zval *clusters_zv;
	raidkon_ufsr_clusters_t clusters;
	zend_string *page;
	ZEND_PARSE_PARAMETERS_START(4, 5)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(next)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(content)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	page = raidkon_ufsr_page_encode_first(
		(int) page_type, (int) cluster_type, &clusters, (uint64_t) next,
		content ? ZSTR_VAL(content) : "", content ? ZSTR_LEN(content) : 0
	);
	if (!page) {
		RETURN_THROWS();
	}
	RETURN_STR(page);
}

PHP_METHOD(raidkon_ufsr_page_layout, encodeContinuationPage)
{
	zend_long chain_start, page_type, cluster_type, next;
	zend_string *content = NULL;
	zval *clusters_zv;
	raidkon_ufsr_clusters_t clusters;
	zend_string *page;
	ZEND_PARSE_PARAMETERS_START(6, 7)
		Z_PARAM_LONG(chain_start)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
		Z_PARAM_LONG(next)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(content)
	ZEND_PARSE_PARAMETERS_END();
	if (!raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	page = raidkon_ufsr_page_encode_continuation(
		(uint64_t) chain_start, &clusters, (int) page_type, (int) cluster_type, (uint64_t) next,
		content ? ZSTR_VAL(content) : "", content ? ZSTR_LEN(content) : 0
	);
	RETURN_STR(page);
}

static const zend_function_entry raidkon_ufsr_page_layout_methods[] = {
	ZEND_ME(raidkon_ufsr_page_layout, read, arginfo_ufsr_page_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_page_layout, headerSize, arginfo_ufsr_page_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_page_layout, encodeFirstPage, arginfo_ufsr_page_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_page_layout, encodeContinuationPage, arginfo_ufsr_page_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* PackSession */
//
// get_gc отдаёт корни сборщику мусора. Буфер gc_data — фиксированного размера
// (Zend даёт 8 слотов), поэтому складывать туда все staged-значения нельзя:
// при записи файла больше страницы их становится больше, и запись уходит за
// границу буфера. Стек затирался, и PHP падал с zend_mm_heap corrupted в
// stopBuffering — до исправления это выглядело как дефект записи.
//
// В staged лежат только строки (ZVAL_STR_COPY в putContent), а не объекты:
// сборщику мусора здесь отдавать нечего. Пустой ответ — не «забыли», а
// точный: у сессии нет ссылок на объекты, которые надо обойти.
static HashTable *raidkon_ufsr_pack_session_get_gc(zend_object *object, zval **gc_data, int *gc_count)
{
	*gc_count = 0;

	return NULL;
}

static void raidkon_ufsr_pack_session_free_obj(zend_object *obj)
{
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(obj);

	zend_hash_destroy(&s->staged);
	zend_object_std_dtor(obj);
	// efree(s) не вызывается: объект выделен ecalloc и освобождается
	// обработчиком std_dtor. Повторный efree — двойное освобождение, из-за
	// которого Zend падал с zend_mm_heap corrupted в stopBuffering.
}

static zend_object *raidkon_ufsr_pack_session_create_obj(zend_class_entry *ce)
{
	raidkon_ufsr_pack_session_object *s = ecalloc(1, sizeof(*s));
	zend_object_std_init(&s->std, ce);
	object_properties_init(&s->std, ce);
	zend_hash_init(&s->staged, 0, NULL, ZVAL_PTR_DTOR, 0);
	s->active = 1;
	s->std.handlers = &raidkon_ufsr_pack_session_handlers;
	return &s->std;
}

raidkon_ufsr_pack_session_object *raidkon_ufsr_pack_session_alloc(bool active)
{
	zend_object *obj = raidkon_ufsr_pack_session_create_obj(raidkon_ufsr_pack_session_ce);
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(obj);

	s->active = active;

	return s;
}

void raidkon_ufsr_pack_session_release(raidkon_ufsr_pack_session_object *session)
{
	if (!session) {
		return;
	}
	OBJ_RELEASE(&session->std);
}

PHP_METHOD(raidkon_ufsr_pack_session, __construct)
{
	bool active = 1;
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(Z_OBJ_P(ZEND_THIS));
	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(active)
	ZEND_PARSE_PARAMETERS_END();
	s->active = active;
}

PHP_METHOD(raidkon_ufsr_pack_session, isActive)
{
	RETURN_BOOL(raidkon_ufsr_pack_session_from_obj(Z_OBJ_P(ZEND_THIS))->active);
}

PHP_METHOD(raidkon_ufsr_pack_session, stage)
{
	zend_string *path, *data;
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(Z_OBJ_P(ZEND_THIS));
	zval data_zv;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();
	ZVAL_STR_COPY(&data_zv, data);
	zend_hash_update(&s->staged, path, &data_zv);
}

PHP_METHOD(raidkon_ufsr_pack_session, sortedPaths)
{
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(Z_OBJ_P(ZEND_THIS));
	zend_string *key;
	zval *val;
	array_init(return_value);
	ZEND_HASH_FOREACH_STR_KEY_VAL(&s->staged, key, val) {
		if (key) {
			add_next_index_str(return_value, zend_string_copy(key));
		}
	} ZEND_HASH_FOREACH_END();
	zend_hash_sort(Z_ARRVAL_P(return_value), raidkon_ufsr_pack_session_str_compare, false);
}

PHP_METHOD(raidkon_ufsr_pack_session, take)
{
	zend_string *path;
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(Z_OBJ_P(ZEND_THIS));
	zval *found;
	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();
	found = zend_hash_find(&s->staged, path);
	if (!found) {
		zend_throw_exception(zend_ce_exception, "staged path missing", 0);
		RETURN_THROWS();
	}
	RETURN_STR_COPY(Z_STR_P(found));
}

PHP_METHOD(raidkon_ufsr_pack_session, close)
{
	raidkon_ufsr_pack_session_object *s = raidkon_ufsr_pack_session_from_obj(Z_OBJ_P(ZEND_THIS));
	s->active = 0;
	zend_hash_clean(&s->staged);
}

static const zend_function_entry raidkon_ufsr_pack_session_methods[] = {
	ZEND_ME(raidkon_ufsr_pack_session, __construct, arginfo_ufsr_superblock_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_pack_session, isActive, arginfo_ufsr_superblock_dataRegionStart, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_pack_session, stage, arginfo_ufsr_internal_toInternal, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_pack_session, sortedPaths, arginfo_ufsr_superblock_dataRegionStart, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_pack_session, take, arginfo_ufsr_internal_norm, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_pack_session, close, arginfo_ufsr_superblock_dataRegionStart, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* PayloadReader */
PHP_METHOD(raidkon_ufsr_payload_reader, read)
{
	zval *image_zv, *clusters_zv;
	zend_long content_offset, logical_size;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	zend_string *data;
	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(content_offset)
		Z_PARAM_LONG(logical_size)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	data = raidkon_ufsr_payload_read(img, &clusters, (uint64_t) content_offset, (int) logical_size);
	RETURN_STR(data);
}

PHP_METHOD(raidkon_ufsr_payload_reader, readRange)
{
	zval *image_zv, *clusters_zv;
	zend_long content_offset, logical_size, offset, length;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	zend_string *data;
	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT_OF_CLASS(clusters_zv, raidkon_ufsr_clusters_ce)
		Z_PARAM_LONG(content_offset)
		Z_PARAM_LONG(logical_size)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	data = raidkon_ufsr_payload_read_range(img, &clusters, (uint64_t) content_offset, (int) logical_size, (int) offset, (int) length);
	RETURN_STR(data);
}

static const zend_function_entry raidkon_ufsr_payload_reader_methods[] = {
	ZEND_ME(raidkon_ufsr_payload_reader, read, arginfo_ufsr_page_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_payload_reader, readRange, arginfo_ufsr_page_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* ImagePacker stub */
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_packer_pack, 0, 2, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, registry, raidkon\\unified\\fs\\interfaces\\RegistryFilesInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_image_packer, pack)
{
	zval *image_zv, *registry_zv;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	zval sb_zv;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_OBJECT(registry_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		zend_throw_exception(zend_ce_exception, "UFSR image missing", 0);
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_image_packer_pack(img, registry_zv, &sb, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_clusters_free(&clusters);
	raidkon_ufsr_superblock_to_zval(&sb, &sb_zv);
	RETURN_COPY_VALUE(&sb_zv);
}

static const zend_function_entry raidkon_ufsr_packer_methods[] = {
	ZEND_ME(raidkon_ufsr_image_packer, pack, arginfo_ufsr_packer_pack, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_bindings(void)
{
	zend_class_entry ce;

	raidkon_ufsr_register_constants_class();

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Wire", raidkon_ufsr_wire_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Superblock", raidkon_ufsr_superblock_methods);
	raidkon_ufsr_superblock_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "rootPageOffset", sizeof("rootPageOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "indexPageOffset", sizeof("indexPageOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "clustersLength", sizeof("clustersLength") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "freeDirsClusterOffset", sizeof("freeDirsClusterOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "freeFilesClusterOffset", sizeof("freeFilesClusterOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_superblock_ce, "size", sizeof("size") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ClustersBlock", raidkon_ufsr_clusters_methods);
	raidkon_ufsr_clusters_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "dirSizesKib", sizeof("dirSizesKib") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "fileSizesKib", sizeof("fileSizesKib") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "dunBits", sizeof("dunBits") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_clusters_ce, "funBits", sizeof("funBits") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "InternalPath", raidkon_ufsr_internal_path_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PathHasher", raidkon_ufsr_path_hasher_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PageView", NULL);
	raidkon_ufsr_page_view_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "pageOffset", sizeof("pageOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "pageType", sizeof("pageType") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "clusterType", sizeof("clusterType") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "pageSizeBytes", sizeof("pageSizeBytes") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "contentOffset", sizeof("contentOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "contentSize", sizeof("contentSize") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "nextOffset", sizeof("nextOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "isContinuation", sizeof("isContinuation") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_page_view_ce, "chainStartOffset", sizeof("chainStartOffset") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PageLayout", raidkon_ufsr_page_layout_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "DirectoryHeader", NULL);
	raidkon_ufsr_directory_header_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_directory_header_ce, "parentPath", sizeof("parentPath") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_directory_header_ce, "endOffset", sizeof("endOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_directory_header_ce, "childrenStart", sizeof("childrenStart") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "IndexHeader", NULL);
	raidkon_ufsr_index_header_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_index_header_ce, "typeIndex", sizeof("typeIndex") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_header_ce, "pathHashSeed", sizeof("pathHashSeed") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_header_ce, "bucketCount", sizeof("bucketCount") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_header_ce, "minHash", sizeof("minHash") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_header_ce, "maxHash", sizeof("maxHash") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_header_ce, "bucketTableOffset", sizeof("bucketTableOffset") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "IndexRecord", NULL);
	raidkon_ufsr_index_record_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_index_record_ce, "offset", sizeof("offset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_record_ce, "hash", sizeof("hash") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_record_ce, "path", sizeof("path") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_record_ce, "parentOffset", sizeof("parentOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_record_ce, "innerParentOffset", sizeof("innerParentOffset") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_index_record_ce, "contentOffset", sizeof("contentOffset") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PayloadPlan", NULL);
	raidkon_ufsr_payload_plan_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_declare_property_null(raidkon_ufsr_payload_plan_ce, "clusterType", sizeof("clusterType") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_payload_plan_ce, "pageType", sizeof("pageType") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_payload_plan_ce, "pages", sizeof("pages") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_payload_plan_ce, "totalBytes", sizeof("totalBytes") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_payload_plan_ce, "pageOffsets", sizeof("pageOffsets") - 1, ZEND_ACC_PUBLIC);

	/* ResolvedEntry registered in raidkon_ufsr_register_writer_classes() */

	raidkon_ufsr_pack_session_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_pack_session_handlers.offset = XtOffsetOf(raidkon_ufsr_pack_session_object, std);
	raidkon_ufsr_pack_session_handlers.free_obj = raidkon_ufsr_pack_session_free_obj;
	raidkon_ufsr_pack_session_handlers.get_gc = raidkon_ufsr_pack_session_get_gc;
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PackSession", raidkon_ufsr_pack_session_methods);
	raidkon_ufsr_pack_session_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_pack_session_ce->create_object = raidkon_ufsr_pack_session_create_obj;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "PayloadReader", raidkon_ufsr_payload_reader_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	raidkon_ufsr_register_freelist_bindings();
	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ImagePacker", raidkon_ufsr_packer_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	raidkon_ufsr_register_writer_classes();
}


