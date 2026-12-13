#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "Zend/zend_smart_str.h"
#include <string.h>

bool raidkon_ufsr_index_read_header(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	raidkon_ufsr_index_header_t *out
)
{
	raidkon_ufsr_page_view_t page;
	zend_string *content;

	if (!raidkon_ufsr_page_read(img, clusters, index_page_offset, -1, -1, &page)) {
		return 0;
	}
	content = raidkon_ufsr_image_read(img, page.content_offset, page.content_size);
	if (ZSTR_LEN(content) < RAIDKON_UFSR_INDEX_HEADER_SIZE) {
		zend_string_release(content);

		return 0;
	}
	out->type_index = raidkon_ufsr_wire_u8(ZSTR_VAL(content), ZSTR_LEN(content), 0) & 0x0F;
	out->path_hash_seed = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), 4);
	out->bucket_count = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), 12);
	out->min_hash = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), 20);
	out->max_hash = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), 28);
	out->bucket_table_offset = page.content_offset + RAIDKON_UFSR_INDEX_HEADER_SIZE;
	zend_string_release(content);

	return 1;
}

bool raidkon_ufsr_index_find_record_offset(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	uint64_t hash,
	uint64_t *out_record_offset
)
{
	raidkon_ufsr_index_header_t header;
	int low, high;

	if (!raidkon_ufsr_index_read_header(img, clusters, index_page_offset, &header)) {
		return 0;
	}
	if (header.type_index != RAIDKON_UFSR_TYPE_INDEX_SORTED_HASH) {
		return 0;
	}
	if (hash < header.min_hash || hash > header.max_hash || header.bucket_count == 0) {
		return 0;
	}
	low = 0;
	high = (int) header.bucket_count - 1;
	while (low <= high) {
		int mid = (low + high) / 2;
		raidkon_ufsr_bucket_entry_t bucket;

		if (!raidkon_ufsr_buckets_read_at(img, clusters, index_page_offset, mid, &bucket)) {
			return 0;
		}
		if (bucket.hash == hash) {
			*out_record_offset = bucket.record_offset;

			return 1;
		}
		if (bucket.hash < hash) {
			low = mid + 1;
		} else {
			high = mid - 1;
		}
	}

	return 0;
}

bool raidkon_ufsr_index_read_record(
	raidkon_ufsr_image_object *img,
	uint64_t record_offset,
	raidkon_ufsr_index_record_t *out
)
{
	zend_string *prefix, *full;
	uint64_t path_size;

	memset(out, 0, sizeof(*out));
	prefix = raidkon_ufsr_image_read(img, (int64_t) record_offset, 16);
	if (ZSTR_LEN(prefix) < 16) {
		zend_string_release(prefix);

		return 0;
	}
	out->offset = (int64_t) record_offset;
	out->hash = raidkon_ufsr_wire_u64le(ZSTR_VAL(prefix), ZSTR_LEN(prefix), 0);
	path_size = raidkon_ufsr_wire_u64le(ZSTR_VAL(prefix), ZSTR_LEN(prefix), 8);
	zend_string_release(prefix);
	full = raidkon_ufsr_image_read(img, (int64_t) record_offset, 40 + (int64_t) path_size);
	if (ZSTR_LEN(full) < 16 + (size_t) path_size) {
		zend_string_release(full);

		return 0;
	}
	out->path = zend_string_init(ZSTR_VAL(full) + 16, (size_t) path_size, 0);
	out->parent_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(full), ZSTR_LEN(full), 16 + (int) path_size);
	out->inner_parent_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(full), ZSTR_LEN(full), 24 + (int) path_size);
	out->content_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(full), ZSTR_LEN(full), 32 + (int) path_size);
	zend_string_release(full);

	return 1;
}

void raidkon_ufsr_index_record_free(raidkon_ufsr_index_record_t *rec)
{
	if (!rec) {
		return;
	}
	if (rec->path) {
		zend_string_release(rec->path);
		rec->path = NULL;
	}
}

uint64_t raidkon_ufsr_directory_end_offset_field_abs(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset
)
{
	raidkon_ufsr_directory_header_t header;
	raidkon_ufsr_page_view_t page;

	if (!raidkon_ufsr_directory_read_header(img, clusters, parent_page_offset, &header)) {
		return 0;
	}
	if (!raidkon_ufsr_page_read(img, clusters, parent_page_offset, -1, -1, &page)) {
		raidkon_ufsr_directory_header_free(&header);

		return 0;
	}
	{
		uint64_t field = (uint64_t) page.content_offset + 8 + ZSTR_LEN(header.parent_path);

		raidkon_ufsr_directory_header_free(&header);

		return field;
	}
}

uint64_t raidkon_ufsr_directory_children_physical_end(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset
)
{
	uint64_t cursor = parent_page_offset;
	uint64_t end = 0;
	bool first = 1;

	while (cursor != 0) {
		raidkon_ufsr_page_view_t page;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		if (first) {
			raidkon_ufsr_directory_header_t header;

			if (raidkon_ufsr_directory_read_header(img, clusters, cursor, &header)) {
				if ((uint64_t) header.children_start > end) {
					end = (uint64_t) header.children_start;
				}
				raidkon_ufsr_directory_header_free(&header);
			}
			first = 0;
		}
		{
			uint64_t page_end = (uint64_t) page.content_offset + (uint64_t) page.content_size;

			if (page_end > end) {
				end = page_end;
			}
		}
		if (page.next_offset == 0) {
			break;
		}
		cursor = page.next_offset;
	}

	return end;
}

bool raidkon_ufsr_directory_ensure_children_capacity(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t parent_page_offset,
	uint64_t required_end_offset
)
{
	while (raidkon_ufsr_directory_children_physical_end(img, clusters, parent_page_offset) < required_end_offset) {
		uint64_t cursor = parent_page_offset;
		uint64_t last_offset = parent_page_offset;
		raidkon_ufsr_page_view_t last_page;

		while (cursor != 0) {
			raidkon_ufsr_page_view_t page;

			if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
				break;
			}
			last_offset = cursor;
			if (page.next_offset == 0) {
				break;
			}
			cursor = page.next_offset;
		}
		if (!raidkon_ufsr_page_read(img, clusters, last_offset, -1, -1, &last_page)) {
			return 0;
		}
		{
			uint64_t new_page_offset = last_offset + (uint64_t) last_page.page_size_bytes;

			if (new_page_offset + (uint64_t) last_page.page_size_bytes > superblock->size) {
				if (!raidkon_ufsr_freelist_grow_image(img, clusters, superblock, "dir", last_page.page_size_bytes)) {
					return 0;
				}
				if (!raidkon_ufsr_superblock_read(img, superblock)) {
					return 0;
				}
			}
			{
				int next_field_offset = last_page.is_continuation
					? (int) last_offset + 9
					: (int) last_offset + 1 + raidkon_ufsr_clusters_dir_type_bytes(clusters);
				zend_string *next_packed = raidkon_ufsr_wire_pack_u64le(new_page_offset);
				zend_string *continuation;

				raidkon_ufsr_image_write(img, next_field_offset, ZSTR_VAL(next_packed), ZSTR_LEN(next_packed));
				zend_string_release(next_packed);
				continuation = raidkon_ufsr_page_encode_continuation(
					parent_page_offset, clusters, RAIDKON_UFSR_PAGE_TYPE_DIR,
					last_page.cluster_type, 0, "", 0
				);
				raidkon_ufsr_image_write(img, (int64_t) new_page_offset, ZSTR_VAL(continuation), ZSTR_LEN(continuation));
				zend_string_release(continuation);
			}
		}
	}

	return 1;
}

uint64_t raidkon_ufsr_directory_reserve_child(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t parent_page_offset,
	int child_size
)
{
	uint64_t field;
	uint64_t end_offset;
	uint64_t child_offset;
	uint64_t new_end;

	if (!raidkon_ufsr_directory_acquire_dirent_lock(img, parent_page_offset)) {
		return 0;
	}
	field = raidkon_ufsr_directory_end_offset_field_abs(img, clusters, parent_page_offset);
	{
		zend_string *end_bytes = raidkon_ufsr_image_read(img, (int64_t) field, 8);

		end_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(end_bytes), ZSTR_LEN(end_bytes), 0);
		zend_string_release(end_bytes);
	}
	child_offset = end_offset;
	new_end = end_offset + (uint64_t) child_size;
	if (!raidkon_ufsr_directory_ensure_children_capacity(img, clusters, superblock, parent_page_offset, new_end)) {
		raidkon_ufsr_directory_release_dirent_lock(img, parent_page_offset);

		return 0;
	}
	{
		zend_string *packed = raidkon_ufsr_wire_pack_u64le(new_end);

		raidkon_ufsr_image_write(img, (int64_t) field, ZSTR_VAL(packed), ZSTR_LEN(packed));
		zend_string_release(packed);
	}
	raidkon_ufsr_directory_release_dirent_lock(img, parent_page_offset);

	return child_offset;
}

bool raidkon_ufsr_directory_write_bytes(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t parent_page_offset,
	uint64_t absolute_offset,
	const char *bytes,
	size_t bytes_len
)
{
	uint64_t cursor = parent_page_offset;
	bool first = 1;
	size_t remaining = bytes_len;
	uint64_t write_at = absolute_offset;

	if (!raidkon_ufsr_directory_ensure_children_capacity(
		img, clusters, superblock, parent_page_offset, absolute_offset + bytes_len
	)) {
		return 0;
	}
	while (remaining > 0 && cursor != 0) {
		raidkon_ufsr_page_view_t page;
		int region_start;
		int region_end;
		size_t take;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		if (first) {
			raidkon_ufsr_directory_header_t header;

			if (!raidkon_ufsr_directory_read_header(img, clusters, cursor, &header)) {
				return 0;
			}
			region_start = header.children_start;
			raidkon_ufsr_directory_header_free(&header);
			first = 0;
		} else {
			region_start = page.content_offset;
		}
		region_end = page.content_offset + page.content_size;
		if (write_at >= (uint64_t) region_end) {
			cursor = page.next_offset;
			continue;
		}
		if (write_at < (uint64_t) region_start) {
			write_at = (uint64_t) region_start;
		}
		take = remaining;
		if (take > (size_t) (region_end - (int64_t) write_at)) {
			take = (size_t) (region_end - (int64_t) write_at);
		}
		raidkon_ufsr_image_write(img, (int64_t) write_at, bytes + (bytes_len - remaining), take);
		remaining -= take;
		write_at += take;
		if (remaining == 0) {
			break;
		}
		cursor = page.next_offset;
	}

	return remaining == 0;
}

uint64_t raidkon_ufsr_directory_parent_page_for_internal(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path
)
{
	zend_string *parent = raidkon_ufsr_internal_path_dirname(internal_path);
	uint64_t result;

	if (ZSTR_LEN(parent) == 0) {
		zend_string_release(parent);

		return superblock->root_page_offset;
	}
	{
		bool trusted = 1;
		raidkon_ufsr_resolved_entry_t entry;

		if (!raidkon_ufsr_path_resolve(img, superblock, clusters, parent, &trusted, 0, &entry)) {
			zend_string_release(parent);
			raidkon_ufsr_throw_runtime("parent directory missing");

			return 0;
		}
		if (entry.type != RAIDKON_UFSR_CHILD_TYPE_DIR) {
			raidkon_ufsr_resolved_entry_free(&entry);
			zend_string_release(parent);
			raidkon_ufsr_throw_runtime("parent directory missing");

			return 0;
		}
		result = entry.content_offset;
		raidkon_ufsr_resolved_entry_free(&entry);
	}
	zend_string_release(parent);

	return result;
}

void raidkon_ufsr_payload_plan_chain(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int data_length,
	int *cluster_type,
	int *pages,
	int *need_bytes
)
{
	int header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);
	int cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);
	int *list = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR ? clusters->dir_sizes_kib : clusters->file_sizes_kib;
	int list_count = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR ? clusters->dir_count : clusters->file_count;
	int picked = 0;
	int i;

	for (i = 0; i < list_count; i++) {
		int page_size = list[i] * 1024;

		if (page_size - header_size >= data_length) {
			picked = i;
			break;
		}
		picked = i;
	}
	{
		int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, picked);
		int first_cap = page_size - header_size;
		int cont_cap = page_size - cont_header;

		*cluster_type = picked;
		if (data_length <= first_cap) {
			*pages = 1;
			*need_bytes = page_size;
		} else {
			int remaining = data_length - first_cap;
			int extra = (remaining + cont_cap - 1) / cont_cap;

			*pages = 1 + extra;
			*need_bytes = page_size * (1 + extra);
		}
	}
}

static uint64_t raidkon_ufsr_payload_allocate_page(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	int page_size,
	uint64_t exclude_start,
	uint64_t exclude_end
)
{
	int attempt;

	for (attempt = 0; attempt < 8; attempt++) {
		uint64_t offset = raidkon_ufsr_freelist_allocate(img, clusters, superblock, type, page_size);

		if (offset == 0) {
			return 0;
		}
		if (exclude_start == 0 && exclude_end == 0
			|| offset + (uint64_t) page_size <= exclude_start
			|| offset >= exclude_end) {
			return offset;
		}
		{
			uint64_t tail = superblock->size;

			if (!raidkon_ufsr_freelist_grow_image(img, clusters, superblock, type, page_size)) {
				return 0;
			}

			return tail;
		}
	}
	raidkon_ufsr_throw_runtime("cannot allocate payload outside directory children");

	return 0;
}

bool raidkon_ufsr_payload_allocate_and_write(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	int page_type,
	const char *data,
	size_t data_len,
	uint64_t exclude_start,
	uint64_t exclude_end,
	raidkon_ufsr_payload_plan_t *out
)
{
	int cluster_type;
	int pages;
	int need_bytes;
	int page_size;
	uint64_t *offsets;
	int i;
	int header_size;
	int cont_header;
	uint64_t chain_start;
	size_t cursor = 0;

	raidkon_ufsr_payload_plan_chain(clusters, page_type, (int) data_len, &cluster_type, &pages, &need_bytes);
	page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	offsets = ecalloc(pages, sizeof(uint64_t));
	{
		const char *list_type = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR ? "dir" : "file";

		for (i = 0; i < pages; i++) {
			offsets[i] = raidkon_ufsr_payload_allocate_page(
				img, clusters, superblock, list_type, page_size, exclude_start, exclude_end
			);
			if (offsets[i] == 0) {
				efree(offsets);

				return 0;
			}
		}
	}
	header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);
	cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);
	chain_start = offsets[0];
	for (i = 0; i < pages; i++) {
		uint64_t next = i + 1 < pages ? offsets[i + 1] : 0;
		zend_string *page;
		size_t chunk_len;

		if (i == 0) {
			chunk_len = (size_t) (page_size - header_size);
			if (chunk_len > data_len) {
				chunk_len = data_len;
			}
			page = raidkon_ufsr_page_encode_first(page_type, cluster_type, clusters, next, data, chunk_len);
			cursor = chunk_len;
		} else {
			chunk_len = (size_t) (page_size - cont_header);
			if (cursor + chunk_len > data_len) {
				chunk_len = data_len - cursor;
			}
			page = raidkon_ufsr_page_encode_continuation(
				chain_start, clusters, page_type, cluster_type, next, data + cursor, chunk_len
			);
			cursor += chunk_len;
		}
		raidkon_ufsr_image_write(img, (int64_t) offsets[i], ZSTR_VAL(page), ZSTR_LEN(page));
		zend_string_release(page);
	}
	out->cluster_type = cluster_type;
	out->page_type = page_type;
	out->pages = pages;
	out->total_bytes = (int) data_len;
	out->page_offsets = ecalloc(pages, sizeof(int64_t));
	for (i = 0; i < pages; i++) {
		out->page_offsets[i] = (int64_t) offsets[i];
	}
	out->page_offset_count = pages;
	efree(offsets);

	return 1;
}

bool raidkon_ufsr_payload_can_write_in_place(
	const raidkon_ufsr_resolved_entry_t *entry,
	const raidkon_ufsr_clusters_t *clusters,
	int new_size
)
{
	/* Эталон: PayloadWriter::canWriteInPlace() — перезапись возможна,
	 * только если новый размер не превышает уже занятый под payload. */
	(void) clusters;
	if (new_size < 0) {
		return 0;
	}
	if ((uint64_t) new_size > entry->size) {
		return 0;
	}

	return entry->content_offset != 0;
}

bool raidkon_ufsr_payload_write_in_place(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_resolved_entry_t *entry,
	const char *data,
	size_t data_len
)
{
	uint64_t cursor = entry->content_offset;
	size_t remaining = data_len;
	const char *ptr = data;

	while (remaining > 0 && cursor != 0) {
		raidkon_ufsr_page_view_t page;
		size_t take;
		smart_str padded = {0};

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		take = remaining;
		if (take > (size_t) page.content_size) {
			take = (size_t) page.content_size;
		}
		smart_str_appendl(&padded, ptr, take);
		for (size_t z = take; z < (size_t) page.content_size; z++) {
			smart_str_appendc(&padded, '\0');
		}
		smart_str_0(&padded);
		raidkon_ufsr_image_write(img, page.content_offset, ZSTR_VAL(padded.s), ZSTR_LEN(padded.s));
		smart_str_free(&padded);
		ptr += take;
		remaining -= take;
		cursor = page.next_offset;
	}

	return remaining == 0;
}

static bool raidkon_ufsr_child_patch_payload_fields(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	int child_offset,
	const raidkon_ufsr_child_record_t *child,
	uint64_t size,
	int cluster_type,
	int pages,
	uint64_t content_offset
)
{
	int type_bytes = child->type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? raidkon_ufsr_clusters_dir_type_bytes(clusters)
		: raidkon_ufsr_clusters_file_type_bytes(clusters);
	int bits = child->type == RAIDKON_UFSR_CHILD_TYPE_DIR ? clusters->dun_bits : clusters->fun_bits;
	zend_string *part;

	part = raidkon_ufsr_wire_pack_u64le(size);
	raidkon_ufsr_image_write(img, child_offset + 29, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u(bits, cluster_type);
	raidkon_ufsr_image_write(img, child_offset + 37, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u16le(pages);
	raidkon_ufsr_image_write(img, child_offset + 37 + type_bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);
	part = raidkon_ufsr_wire_pack_u64le(content_offset);
	raidkon_ufsr_image_write(img, child_offset + 39 + type_bytes, ZSTR_VAL(part), ZSTR_LEN(part));
	zend_string_release(part);

	return 1;
}

bool raidkon_ufsr_child_patch_payload_meta(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	int child_offset,
	uint64_t size,
	int cluster_type,
	int pages,
	uint64_t content_offset
)
{
	raidkon_ufsr_child_record_t child;
	zend_string *encoded;
	int on_disk_size;

	if (!raidkon_ufsr_child_read(img, clusters, child_offset, &child)) {
		return 0;
	}
	on_disk_size = raidkon_ufsr_child_size_bytes(clusters, child.type, child.name);
	encoded = raidkon_ufsr_child_encode_state(
		clusters, &child, size, cluster_type, pages, content_offset
	);
	if ((int) ZSTR_LEN(encoded) == on_disk_size) {
		raidkon_ufsr_image_write(img, child_offset, ZSTR_VAL(encoded), ZSTR_LEN(encoded));
		zend_string_release(encoded);
		raidkon_ufsr_child_record_free(&child);

		return 1;
	}
	zend_string_release(encoded);
	raidkon_ufsr_child_patch_payload_fields(
		img, clusters, child_offset, &child, size, cluster_type, pages, content_offset
	);
	raidkon_ufsr_child_record_free(&child);

	return 1;
}

bool raidkon_ufsr_child_patch_deleted(raidkon_ufsr_image_object *img, int offset, bool deleted)
{
	zend_string *flags_bytes = raidkon_ufsr_image_read(img, offset, 1);
	uint8_t flags;

	if (ZSTR_LEN(flags_bytes) < 1) {
		zend_string_release(flags_bytes);

		return 0;
	}
	flags = (uint8_t) ZSTR_VAL(flags_bytes)[0];
	zend_string_release(flags_bytes);
	flags = deleted ? (flags | 4) : (flags & ~4);
	{
		zend_string *packed = raidkon_ufsr_wire_pack_u8((int) flags);

		raidkon_ufsr_image_write(img, offset, ZSTR_VAL(packed), ZSTR_LEN(packed));
		zend_string_release(packed);
	}

	return 1;
}

bool raidkon_ufsr_child_patch_times(
	raidkon_ufsr_image_object *img, int offset, int mtime, int atime, int ctime
)
{
	if (mtime >= 0) {
		zend_string *p = raidkon_ufsr_wire_pack_u32le(mtime);

		raidkon_ufsr_image_write(img, offset + 5, ZSTR_VAL(p), ZSTR_LEN(p));
		zend_string_release(p);
	}
	if (atime >= 0) {
		zend_string *p = raidkon_ufsr_wire_pack_u32le(atime);

		raidkon_ufsr_image_write(img, offset + 9, ZSTR_VAL(p), ZSTR_LEN(p));
		zend_string_release(p);
	}
	if (ctime >= 0) {
		zend_string *p = raidkon_ufsr_wire_pack_u32le(ctime);

		raidkon_ufsr_image_write(img, offset + 13, ZSTR_VAL(p), ZSTR_LEN(p));
		zend_string_release(p);
	}

	return 1;
}

bool raidkon_ufsr_child_patch_mode_owner(
	raidkon_ufsr_image_object *img, int offset, int mode, int uid, int gid
)
{
	if (mode >= 0) {
		zend_string *p = raidkon_ufsr_wire_pack_u32le(mode);

		raidkon_ufsr_image_write(img, offset + 17, ZSTR_VAL(p), ZSTR_LEN(p));
		zend_string_release(p);
	}
	if (uid >= 0) {
		zend_string *p = raidkon_ufsr_wire_pack_u16le(uid);

		raidkon_ufsr_image_write(img, offset + 21, ZSTR_VAL(p), ZSTR_LEN(p));
		zend_string_release(p);
	}
	if (gid >= 0) {
		zend_string *p = raidkon_ufsr_wire_pack_u16le(gid);

		raidkon_ufsr_image_write(img, offset + 23, ZSTR_VAL(p), ZSTR_LEN(p));
		zend_string_release(p);
	}

	return 1;
}

bool raidkon_ufsr_payload_rewrite_existing(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_resolved_entry_t *entry,
	const char *data,
	size_t data_len,
	raidkon_ufsr_payload_plan_t *out
)
{
	int page_type = entry->type == RAIDKON_UFSR_CHILD_TYPE_DIR
		? RAIDKON_UFSR_PAGE_TYPE_DIR
		: (entry->type == RAIDKON_UFSR_CHILD_TYPE_SYMLINK ? RAIDKON_UFSR_PAGE_TYPE_SYMLINK : RAIDKON_UFSR_PAGE_TYPE_FILE);
	raidkon_ufsr_child_record_t child;
	int cluster_type;
	int pages;
	int need_bytes;

	if (!raidkon_ufsr_child_read(img, clusters, entry->child_offset, &child)) {
		return 0;
	}
	raidkon_ufsr_payload_plan_chain(clusters, page_type, (int) data_len, &cluster_type, &pages, &need_bytes);
	if (pages == child.pages && cluster_type == child.cluster_type) {
		if (!raidkon_ufsr_payload_write_in_place(img, clusters, entry, data, data_len)) {
			raidkon_ufsr_child_record_free(&child);

			return 0;
		}
		if (!raidkon_ufsr_child_patch_payload_meta(
			img, clusters, entry->child_offset, data_len,
			child.cluster_type, child.pages, entry->content_offset
		)) {
			raidkon_ufsr_child_record_free(&child);

			return 0;
		}
		out->cluster_type = child.cluster_type;
		out->page_type = page_type;
		out->pages = child.pages;
		out->total_bytes = (int) data_len;
		out->page_offsets = ecalloc(1, sizeof(int64_t));
		out->page_offsets[0] = (int64_t) entry->content_offset;
		out->page_offset_count = 1;
		raidkon_ufsr_child_record_free(&child);

		return 1;
	}
	{
		int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, child.cluster_type);
		int header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);

		if (data_len <= (size_t) (page_size - header_size) && pages == 1 && child.pages == 1) {
			if (!raidkon_ufsr_payload_write_in_place(img, clusters, entry, data, data_len)) {
				raidkon_ufsr_child_record_free(&child);

				return 0;
			}
			if (!raidkon_ufsr_child_patch_payload_meta(
				img, clusters, entry->child_offset, data_len,
				child.cluster_type, child.pages, entry->content_offset
			)) {
				raidkon_ufsr_child_record_free(&child);

				return 0;
			}
			out->cluster_type = child.cluster_type;
			out->page_type = page_type;
			out->pages = 1;
			out->total_bytes = (int) data_len;
			out->page_offsets = ecalloc(1, sizeof(int64_t));
			out->page_offsets[0] = (int64_t) entry->content_offset;
			out->page_offset_count = 1;
			raidkon_ufsr_child_record_free(&child);

			return 1;
		}
	}
	raidkon_ufsr_freelist_release_chain(
		img, clusters, superblock, entry->content_offset, child.pages, page_type, child.cluster_type
	);
	raidkon_ufsr_child_record_free(&child);
	if (!raidkon_ufsr_payload_allocate_and_write(
		img, clusters, superblock, page_type, data, data_len, 0, 0, out
	)) {
		return 0;
	}
	raidkon_ufsr_child_patch_payload_meta(
		img, clusters, entry->child_offset, data_len,
		out->cluster_type, out->pages, (uint64_t) out->page_offsets[0]
	);

	return 1;
}

uint64_t raidkon_ufsr_index_allocate_record(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	zend_string *path
)
{
	int size = 40 + (int) ZSTR_LEN(path);

	return raidkon_ufsr_freelist_allocate(img, clusters, superblock, "file", size);
}

bool raidkon_ufsr_index_write_record(
	raidkon_ufsr_image_object *img,
	uint64_t record_offset,
	zend_string *path,
	uint64_t seed,
	uint64_t parent_offset,
	uint64_t inner_parent_offset,
	uint64_t content_offset
)
{
	smart_str bytes = {0};
	uint64_t hash = raidkon_ufsr_path_hash(path, seed);
	zend_string *parts[6];

	parts[0] = raidkon_ufsr_wire_pack_u64le(hash);
	parts[1] = raidkon_ufsr_wire_pack_u64le(ZSTR_LEN(path));
	parts[2] = raidkon_ufsr_wire_pack_u64le(parent_offset);
	parts[3] = raidkon_ufsr_wire_pack_u64le(inner_parent_offset);
	parts[4] = raidkon_ufsr_wire_pack_u64le(content_offset);
	smart_str_appendl(&bytes, ZSTR_VAL(parts[0]), ZSTR_LEN(parts[0]));
	smart_str_appendl(&bytes, ZSTR_VAL(parts[1]), ZSTR_LEN(parts[1]));
	smart_str_appendl(&bytes, ZSTR_VAL(path), ZSTR_LEN(path));
	smart_str_appendl(&bytes, ZSTR_VAL(parts[2]), ZSTR_LEN(parts[2]));
	smart_str_appendl(&bytes, ZSTR_VAL(parts[3]), ZSTR_LEN(parts[3]));
	smart_str_appendl(&bytes, ZSTR_VAL(parts[4]), ZSTR_LEN(parts[4]));
	zend_string_release(parts[0]);
	zend_string_release(parts[1]);
	zend_string_release(parts[2]);
	zend_string_release(parts[3]);
	zend_string_release(parts[4]);
	smart_str_0(&bytes);

	return raidkon_ufsr_image_write(img, (int64_t) record_offset, ZSTR_VAL(bytes.s), ZSTR_LEN(bytes.s));
}

static bool raidkon_ufsr_index_rewrite_buckets(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	raidkon_ufsr_bucket_entry_t *buckets,
	int bucket_count
)
{
	raidkon_ufsr_page_view_t page;

	if (!raidkon_ufsr_buckets_write_all(img, clusters, superblock, superblock->index_page_offset, buckets, bucket_count)) {
		return 0;
	}
	if (!raidkon_ufsr_page_read(img, clusters, superblock->index_page_offset, -1, -1, &page)) {
		return 0;
	}
	{
		zend_string *count_packed = raidkon_ufsr_wire_pack_u64le((uint64_t) bucket_count);

		raidkon_ufsr_image_write(img, page.content_offset + 12, ZSTR_VAL(count_packed), ZSTR_LEN(count_packed));
		zend_string_release(count_packed);
	}
	if (bucket_count == 0) {
		zend_string *zero = raidkon_ufsr_wire_pack_u64le(0);

		raidkon_ufsr_image_write(img, page.content_offset + 20, ZSTR_VAL(zero), ZSTR_LEN(zero));
		raidkon_ufsr_image_write(img, page.content_offset + 28, ZSTR_VAL(zero), ZSTR_LEN(zero));
		zend_string_release(zero);
	} else {
		zend_string *min_h = raidkon_ufsr_wire_pack_u64le(buckets[0].hash);
		zend_string *max_h = raidkon_ufsr_wire_pack_u64le(buckets[bucket_count - 1].hash);

		raidkon_ufsr_image_write(img, page.content_offset + 20, ZSTR_VAL(min_h), ZSTR_LEN(min_h));
		raidkon_ufsr_image_write(img, page.content_offset + 28, ZSTR_VAL(max_h), ZSTR_LEN(max_h));
		zend_string_release(min_h);
		zend_string_release(max_h);
	}

	return 1;
}

bool raidkon_ufsr_index_insert(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	zend_string *path,
	uint64_t parent_offset,
	uint64_t child_offset,
	uint64_t content_offset
)
{
	raidkon_ufsr_index_header_t header;
	raidkon_ufsr_bucket_entry_t *buckets;
	int bucket_count;
	uint64_t hash;
	uint64_t record_offset;
	int i;

	if (superblock->index_page_offset == 0) {
		return 1;
	}
	if (!raidkon_ufsr_index_read_header(img, clusters, superblock->index_page_offset, &header)) {
		return 0;
	}
	hash = raidkon_ufsr_path_hash(path, header.path_hash_seed);
	record_offset = raidkon_ufsr_index_allocate_record(img, clusters, superblock, path);
	if (record_offset == 0) {
		return 0;
	}
	if (!raidkon_ufsr_index_write_record(
		img, record_offset, path, header.path_hash_seed,
		parent_offset, child_offset - parent_offset, content_offset
	)) {
		return 0;
	}
	buckets = ecalloc((size_t) header.bucket_count + 1, sizeof(raidkon_ufsr_bucket_entry_t));
	if (!raidkon_ufsr_buckets_read_all(
		img, clusters, superblock->index_page_offset, (int) header.bucket_count, buckets
	)) {
		efree(buckets);

		return 0;
	}
	bucket_count = (int) header.bucket_count;
	buckets[bucket_count].hash = hash;
	buckets[bucket_count].record_offset = record_offset;
	bucket_count++;
	/* sort by hash */
	for (i = 0; i < bucket_count - 1; i++) {
		int j;

		for (j = i + 1; j < bucket_count; j++) {
			if (buckets[i].hash > buckets[j].hash) {
				raidkon_ufsr_bucket_entry_t tmp = buckets[i];

				buckets[i] = buckets[j];
				buckets[j] = tmp;
			}
		}
	}
	if (!raidkon_ufsr_index_rewrite_buckets(img, clusters, superblock, buckets, bucket_count)) {
		efree(buckets);

		return 0;
	}
	efree(buckets);

	return 1;
}

bool raidkon_ufsr_index_remove(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	zend_string *path
)
{
	raidkon_ufsr_index_header_t header;
	raidkon_ufsr_bucket_entry_t *all;
	raidkon_ufsr_bucket_entry_t *kept;
	int kept_count = 0;
	uint64_t hash;
	int i;

	if (superblock->index_page_offset == 0) {
		return 1;
	}
	if (!raidkon_ufsr_index_read_header(img, clusters, superblock->index_page_offset, &header)) {
		return 0;
	}
	hash = raidkon_ufsr_path_hash(path, header.path_hash_seed);
	all = ecalloc((size_t) header.bucket_count, sizeof(raidkon_ufsr_bucket_entry_t));
	if (!raidkon_ufsr_buckets_read_all(img, clusters, superblock->index_page_offset, (int) header.bucket_count, all)) {
		efree(all);

		return 0;
	}
	kept = ecalloc((size_t) header.bucket_count, sizeof(raidkon_ufsr_bucket_entry_t));
	for (i = 0; i < (int) header.bucket_count; i++) {
		if (all[i].hash != hash) {
			kept[kept_count++] = all[i];
		}
	}
	efree(all);
	if (!raidkon_ufsr_index_rewrite_buckets(img, clusters, superblock, kept, kept_count)) {
		efree(kept);

		return 0;
	}
	efree(kept);

	return 1;
}

void raidkon_ufsr_payload_plan_free(raidkon_ufsr_payload_plan_t *plan)
{
	if (plan && plan->page_offsets) {
		efree(plan->page_offsets);
		plan->page_offsets = NULL;
		plan->page_offset_count = 0;
	}
}
