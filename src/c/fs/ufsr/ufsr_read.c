#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "Zend/zend_smart_str.h"
#include <string.h>

bool raidkon_ufsr_directory_read_header(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset, raidkon_ufsr_directory_header_t *out
)
{
	raidkon_ufsr_page_view_t page;
	zend_string *content;
	uint64_t parent_path_size;

	if (!raidkon_ufsr_page_read(img, clusters, parent_page_offset, -1, -1, &page)) {
		return 0;
	}
	content = raidkon_ufsr_image_read(img, page.content_offset, page.content_size);
	parent_path_size = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), 0);
	if (parent_path_size > 0) {
		out->parent_path = zend_string_init(ZSTR_VAL(content) + 8, (size_t) parent_path_size, 0);
	} else {
		out->parent_path = ZSTR_EMPTY_ALLOC();
	}
	out->end_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), 8 + (int) parent_path_size);
	out->children_start = page.content_offset + 16 + (int) parent_path_size;
	zend_string_release(content);

	return 1;
}

void raidkon_ufsr_directory_header_free(raidkon_ufsr_directory_header_t *hdr)
{
	if (hdr && hdr->parent_path) {
		zend_string_release(hdr->parent_path);
		hdr->parent_path = NULL;
	}
}

struct raidkon_ufsr_find_child_ctx {
	zend_string *name;
	raidkon_ufsr_child_record_t found;
	bool have;
};

static void raidkon_ufsr_find_child_consumer(raidkon_ufsr_child_record_t *child, void *raw_ctx)
{
	struct raidkon_ufsr_find_child_ctx *c = (struct raidkon_ufsr_find_child_ctx *) raw_ctx;

	if (zend_string_equals(child->name, c->name)) {
		raidkon_ufsr_child_record_free(&c->found);
		memcpy(&c->found, child, sizeof(c->found));
		c->found.name = zend_string_copy(child->name);
		c->have = 1;
	}
}

void raidkon_ufsr_directory_each_child(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset, raidkon_ufsr_child_consumer_fn consumer, void *ctx
)
{
	raidkon_ufsr_directory_header_t header;
	uint64_t end_offset;
	uint64_t page_cursor;
	bool first = 1;

	if (!raidkon_ufsr_directory_read_header(img, clusters, parent_page_offset, &header)) {
		return;
	}
	end_offset = header.end_offset;
	page_cursor = parent_page_offset;

	while (page_cursor != 0) {
		raidkon_ufsr_page_view_t page;
		int region_start;
		int content_end;
		int offset;

		if (!raidkon_ufsr_page_read(img, clusters, page_cursor, -1, -1, &page)) {
			break;
		}
		region_start = first ? header.children_start : page.content_offset;
		content_end = page.content_offset + page.content_size;
		offset = region_start;
		first = 0;

		while (offset < content_end && (uint64_t) offset < end_offset) {
			raidkon_ufsr_child_record_t child;

			if (content_end - offset < 37) {
				break;
			}
			if (!raidkon_ufsr_child_read(img, clusters, offset, &child)) {
				break;
			}
			if (ZSTR_LEN(child.name) == 0) {
				raidkon_ufsr_child_record_free(&child);
				break;
			}
			{
				int step = raidkon_ufsr_child_size_bytes(clusters, child.type, child.name);
				if (step <= 0 || offset + step > content_end) {
					raidkon_ufsr_child_record_free(&child);
					break;
				}
				if (!child.deleted) {
					consumer(&child, ctx);
				}
				raidkon_ufsr_child_record_free(&child);
				offset += step;
			}
		}
		if (page.next_offset == 0 || (uint64_t) offset >= end_offset) {
			break;
		}
		page_cursor = page.next_offset;
	}
	raidkon_ufsr_directory_header_free(&header);
}

struct raidkon_ufsr_list_active_names_ctx {
	zval *names;
};

static void raidkon_ufsr_list_active_names_consumer(raidkon_ufsr_child_record_t *child, void *raw_ctx)
{
	struct raidkon_ufsr_list_active_names_ctx *ctx = (struct raidkon_ufsr_list_active_names_ctx *) raw_ctx;

	if (child->deleted || ZSTR_LEN(child->name) == 0) {
		return;
	}

	add_next_index_str(ctx->names, zend_string_copy(child->name));
}

void raidkon_ufsr_directory_list_active_child_names(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t dir_page_offset,
	zval *return_value
)
{
	struct raidkon_ufsr_list_active_names_ctx ctx;

	if (!img || !clusters || !return_value || Z_TYPE_P(return_value) != IS_ARRAY) {
		return;
	}

	ctx.names = return_value;
	raidkon_ufsr_directory_each_child(
		img, clusters, dir_page_offset, raidkon_ufsr_list_active_names_consumer, &ctx
	);
}

bool raidkon_ufsr_directory_find_child(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset, zend_string *name, raidkon_ufsr_child_record_t *out
)
{
	struct raidkon_ufsr_find_child_ctx ctx;

	memset(&ctx, 0, sizeof(ctx));
	ctx.name = name;
	ctx.have = 0;
	raidkon_ufsr_directory_each_child(img, clusters, parent_page_offset, raidkon_ufsr_find_child_consumer, &ctx);
	if (!ctx.have) {
		return 0;
	}
	memcpy(out, &ctx.found, sizeof(*out));
	out->name = zend_string_copy(ctx.found.name);
	raidkon_ufsr_child_record_free(&ctx.found);

	return 1;
}

zend_string *raidkon_ufsr_payload_read_range(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t content_offset, int logical_size, int offset, int length
)
{
	smart_str result = {0};
	int skip = offset;
	int remaining_len = length;
	uint64_t cursor = content_offset;

	if (logical_size <= 0 || length <= 0 || offset >= logical_size) {
		return ZSTR_EMPTY_ALLOC();
	}
	if (length > logical_size - offset) {
		remaining_len = logical_size - offset;
	}

	while (remaining_len > 0 && cursor != 0) {
		raidkon_ufsr_page_view_t page;
		int page_bytes;
		int start;
		int available;
		int take;
		zend_string *chunk;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		page_bytes = page.content_size;
		if (skip >= page_bytes) {
			skip -= page_bytes;
			cursor = page.next_offset;
			continue;
		}
		start = page.content_offset + skip;
		available = page_bytes - skip;
		take = remaining_len < available ? remaining_len : available;
		chunk = raidkon_ufsr_image_read(img, start, take);
		smart_str_appendl(&result, ZSTR_VAL(chunk), ZSTR_LEN(chunk));
		zend_string_release(chunk);
		remaining_len -= take;
		skip = 0;
		cursor = page.next_offset;
	}
	smart_str_0(&result);

	return result.s ? result.s : ZSTR_EMPTY_ALLOC();
}

zend_string *raidkon_ufsr_payload_read(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t content_offset, int logical_size
)
{
	return raidkon_ufsr_payload_read_range(img, clusters, content_offset, logical_size, 0, logical_size);
}

static bool raidkon_ufsr_resolved_from_child(
	zend_string *internal_path, raidkon_ufsr_child_record_t *child,
	uint64_t parent_page_offset, raidkon_ufsr_resolved_entry_t *out
)
{
	out->internal_path = zend_string_copy(internal_path);
	out->type = child->type;
	out->mode = child->mode;
	out->uid = child->uid;
	out->gid = child->gid;
	out->atime = child->atime;
	out->mtime = child->last_update_at;
	out->ctime = child->ctime;
	out->size = child->size;
	out->content_offset = child->content_offset;
	out->parent_page_offset = parent_page_offset;
	out->child_offset = child->offset;
	out->symlink_target = NULL;

	return 1;
}

static bool raidkon_ufsr_resolve_tree(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	raidkon_ufsr_resolved_entry_t *out
)
{
	zend_string *segments_copy;
	char *save = NULL;
	char *token;
	uint64_t dir_offset = superblock->root_page_offset;
	zend_string *current_path = ZSTR_EMPTY_ALLOC();

	segments_copy = zend_string_copy(internal_path);
	token = php_strtok_r(ZSTR_VAL(segments_copy), "/", &save);
	while (token) {
		zend_string *seg = zend_string_init(token, strlen(token), 0);
		raidkon_ufsr_child_record_t child;
		zend_string *next_path;
		char *next_token;

		if (!raidkon_ufsr_directory_find_child(img, clusters, dir_offset, seg, &child)) {
			zend_string_release(seg);
			zend_string_release(segments_copy);
			zend_string_release(current_path);

			return 0;
		}
		next_path = raidkon_ufsr_internal_path_join(current_path, seg);
		zend_string_release(current_path);
		zend_string_release(seg);
		next_token = php_strtok_r(NULL, "/", &save);
		if (!next_token) {
			raidkon_ufsr_resolved_from_child(next_path, &child, dir_offset, out);
			raidkon_ufsr_child_record_free(&child);
			zend_string_release(next_path);
			zend_string_release(segments_copy);

			return 1;
		}
		if (child.type != RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_child_record_free(&child);
			zend_string_release(next_path);
			zend_string_release(segments_copy);

			return 0;
		}
		dir_offset = child.content_offset;
		current_path = next_path;
		raidkon_ufsr_child_record_free(&child);
		token = next_token;
	}
	zend_string_release(segments_copy);
	zend_string_release(current_path);

	return 0;
}

static bool raidkon_ufsr_resolve_hydrate_from_index(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_index_record_t *record,
	raidkon_ufsr_resolved_entry_t *out
)
{
	uint64_t child_offset = record->parent_offset + record->inner_parent_offset;
	raidkon_ufsr_child_record_t child;
	zend_string *base;

	if (!raidkon_ufsr_child_read(img, clusters, (int64_t) child_offset, &child)) {
		return 0;
	}
	if (child.deleted) {
		raidkon_ufsr_child_record_free(&child);

		return 0;
	}
	base = raidkon_ufsr_internal_path_basename(record->path);
	if (!zend_string_equals(base, child.name)) {
		zend_string_release(base);
		raidkon_ufsr_child_record_free(&child);

		return 0;
	}
	zend_string_release(base);
	raidkon_ufsr_resolved_from_child(record->path, &child, record->parent_offset, out);
	raidkon_ufsr_child_record_free(&child);

	return 1;
}

static bool raidkon_ufsr_resolve_via_index(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	raidkon_ufsr_resolved_entry_t *out
)
{
	raidkon_ufsr_index_header_t header;
	uint64_t record_offset;
	raidkon_ufsr_index_record_t record;
	uint64_t hash;

	if (!raidkon_ufsr_index_read_header(img, clusters, superblock->index_page_offset, &header)) {
		return 0;
	}
	hash = raidkon_ufsr_path_hash(internal_path, header.path_hash_seed);
	if (!raidkon_ufsr_index_find_record_offset(img, clusters, superblock->index_page_offset, hash, &record_offset)) {
		return 0;
	}
	if (!raidkon_ufsr_index_read_record(img, record_offset, &record)) {
		return 0;
	}
	if (!zend_string_equals(record.path, internal_path) || record.hash != hash) {
		raidkon_ufsr_index_record_free(&record);

		return 0;
	}
	if (!raidkon_ufsr_resolve_hydrate_from_index(img, clusters, &record, out)) {
		raidkon_ufsr_index_record_free(&record);

		return 0;
	}
	raidkon_ufsr_index_record_free(&record);

	return 1;
}

// raidkon_ufsr_path_invalidate_index — забыть доверие к индексу в памяти.
//
// Промах поиска через индекс означает «этого пути в индексе нет», а не
// «индекс невалиден»: он построен по одному снимку дерева, и пути, добавленные
// после (например, putContent при упаковке), в нём отсутствуют. Прежняя
// версия вдобавок обнуляла index_page_offset в суперблоке — то есть стирала
// индекс на диске. Упаковщик вызывает putContent после initRegistryFiles, и
// первый же промах оставлял собранный бандл без индекса вовсе: чтение шло
// обходом дерева, а часть страниц отдавалась нулями (PHP выводил их как текст).
//
// Поэтому параметры img/superblock/allow_write больше не нужны: функция
// только снимает флаг в памяти. Индекс на диске остаётся — неполный, но
// валидный для тех путей, что в нём есть; промах ведёт в обход дерева.
static void raidkon_ufsr_path_invalidate_index(bool *index_trusted)
{
	*index_trusted = 0;
}

void raidkon_ufsr_resolved_entry_free(raidkon_ufsr_resolved_entry_t *entry)
{
	if (!entry) {
		return;
	}
	if (entry->internal_path) {
		zend_string_release(entry->internal_path);
		entry->internal_path = NULL;
	}
	if (entry->symlink_target) {
		zend_string_release(entry->symlink_target);
		entry->symlink_target = NULL;
	}
}

bool raidkon_ufsr_path_resolve(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	bool *index_trusted,
	bool allow_write,
	raidkon_ufsr_resolved_entry_t *out
)
{
	zend_string *norm;

	norm = raidkon_ufsr_internal_path_norm(internal_path);
	if (ZSTR_LEN(norm) == 0) {
		time_t now = time(NULL);
		out->internal_path = ZSTR_EMPTY_ALLOC();
		out->type = RAIDKON_UFSR_CHILD_TYPE_DIR;
		out->mode = 0755;
		out->uid = 0;
		out->gid = 0;
		out->atime = (uint32_t) now;
		out->mtime = (uint32_t) now;
		out->ctime = (uint32_t) now;
		out->size = 0;
		out->content_offset = superblock->root_page_offset;
		out->parent_page_offset = superblock->root_page_offset;
		out->child_offset = 0;
		out->symlink_target = NULL;
		zend_string_release(norm);

		return 1;
	}

	if (index_trusted && *index_trusted && superblock->index_page_offset != 0) {
		if (raidkon_ufsr_resolve_via_index(img, superblock, clusters, norm, out)) {
			zend_string_release(norm);
			if (out->type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK && !out->symlink_target) {
				out->symlink_target = raidkon_ufsr_payload_read(
					img, clusters, out->content_offset, (int) out->size
				);
			}

			return 1;
		}
		raidkon_ufsr_path_invalidate_index(index_trusted);
	}

	if (!raidkon_ufsr_resolve_tree(img, superblock, clusters, norm, out)) {
		zend_string_release(norm);

		return 0;
	}
	zend_string_release(norm);

	if (out->type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK && !out->symlink_target) {
		zend_string *target = raidkon_ufsr_payload_read(img, clusters, out->content_offset, (int) out->size);
		out->symlink_target = target;
	}

	return 1;
}

