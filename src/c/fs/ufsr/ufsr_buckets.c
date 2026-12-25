#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "Zend/zend_smart_str.h"
#include <string.h>

void raidkon_ufsr_blob_chunks_free(raidkon_ufsr_blob_chunks_t *c)
{
	int i;

	if (!c) {
		return;
	}
	for (i = 0; i < c->count; i++) {
		efree(c->chunks[i]);
	}
	efree(c->chunks);
	efree(c->lens);
	c->chunks = NULL;
	c->lens = NULL;
	c->count = 0;
}

static void raidkon_ufsr_blob_chunks_push(
	raidkon_ufsr_blob_chunks_t *out,
	const char *data,
	size_t len,
	int *cap
)
{
	if (out->count >= *cap) {
		*cap = *cap < 4 ? 4 : *cap * 2;
		out->chunks = erealloc(out->chunks, (size_t) *cap * sizeof(char *));
		out->lens = erealloc(out->lens, (size_t) *cap * sizeof(size_t));
	}
	out->chunks[out->count] = emalloc(len + 1);
	if (len > 0) {
		memcpy(out->chunks[out->count], data, len);
	}
	out->chunks[out->count][len] = '\0';
	out->lens[out->count] = len;
	out->count++;
}

static raidkon_ufsr_blob_chunks_t raidkon_ufsr_split_blob(const char *blob, size_t blob_len, int first_cap, int cont_cap)
{
	raidkon_ufsr_blob_chunks_t out = {NULL, NULL, 0};
	int cap = 4;
	size_t pos = 0;

	out.chunks = ecalloc((size_t) cap, sizeof(char *));
	out.lens = ecalloc((size_t) cap, sizeof(size_t));
	if (blob_len == 0) {
		raidkon_ufsr_blob_chunks_push(&out, "", 0, &cap);

		return out;
	}
	while (pos < blob_len) {
		size_t take = blob_len - pos;
		int limit = out.count == 0 ? first_cap : cont_cap;

		if (limit <= 0) {
			// Некуда делить: без этого take = 0, pos не растёт — цикл
			// не заканчивается и память кончается.
			break;
		}
		if ((int) take > limit) {
			take = (size_t) limit;
		}
		raidkon_ufsr_blob_chunks_push(&out, blob + pos, take, &cap);
		pos += take;
	}

	return out;
}

static bool raidkon_ufsr_encode_chain(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	uint64_t *offsets,
	int offset_count,
	raidkon_ufsr_blob_chunks_t *chunks,
	const char *header_prefix,
	size_t header_prefix_len
)
{
	int i;

	for (i = 0; i < chunks->count; i++) {
		uint64_t next = i + 1 < offset_count ? offsets[i + 1] : 0;
		zend_string *page;
		size_t chunk_len = chunks->lens[i];

		if (i == 0) {
			smart_str content = {0};

			smart_str_appendl(&content, header_prefix, header_prefix_len);
			smart_str_appendl(&content, chunks->chunks[i], chunk_len);
			smart_str_0(&content);
			page = raidkon_ufsr_page_encode_first(
				page_type, cluster_type, clusters, next,
				ZSTR_VAL(content.s), ZSTR_LEN(content.s)
			);
			smart_str_free(&content);
		} else {
			page = raidkon_ufsr_page_encode_continuation(
				offsets[0], clusters, page_type, cluster_type, next,
				chunks->chunks[i], chunk_len
			);
		}
		if (!raidkon_ufsr_image_write(img, (int64_t) offsets[i], ZSTR_VAL(page), ZSTR_LEN(page))) {
			zend_string_release(page);

			return 0;
		}
		zend_string_release(page);
	}

	return 1;
}

int raidkon_ufsr_buckets_sequential_page_count(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	int first_page_prefix_len,
	int blob_len
)
{
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	int header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);
	int cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);
	int first_cap = page_size - header_size - first_page_prefix_len;
	int cont_cap = page_size - cont_header;
	raidkon_ufsr_blob_chunks_t chunks;
	int count;
	char *zeros = NULL;

	if (blob_len > 0) {
		zeros = ecalloc(1, (size_t) blob_len);
		chunks = raidkon_ufsr_split_blob(zeros, (size_t) blob_len, first_cap, cont_cap);
		efree(zeros);
	} else {
		chunks = raidkon_ufsr_split_blob("", 0, first_cap, cont_cap);
	}
	count = chunks.count;
	raidkon_ufsr_blob_chunks_free(&chunks);

	return count;
}

bool raidkon_ufsr_buckets_write_chain_sequential(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	uint64_t cursor,
	const char *first_page_prefix,
	size_t first_page_prefix_len,
	const char *blob,
	size_t blob_len,
	uint64_t *out_start,
	uint64_t *out_end
)
{
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	int header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);
	int cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);
	int first_cap = page_size - header_size - (int) first_page_prefix_len;
	int cont_cap = page_size - cont_header;
	raidkon_ufsr_blob_chunks_t chunks;
	uint64_t *offsets;
	int i;

	chunks = raidkon_ufsr_split_blob(blob, blob_len, first_cap, cont_cap);
	offsets = ecalloc(chunks.count, sizeof(uint64_t));
	offsets[0] = cursor;
	for (i = 1; i < chunks.count; i++) {
		offsets[i] = offsets[i - 1] + (uint64_t) page_size;
	}
	if (!raidkon_ufsr_encode_chain(img, clusters, page_type, cluster_type, offsets, chunks.count, &chunks, first_page_prefix, first_page_prefix_len)) {
		efree(offsets);
		raidkon_ufsr_blob_chunks_free(&chunks);

		return 0;
	}
	if (out_start) {
		*out_start = cursor;
	}
	if (out_end) {
		*out_end = offsets[chunks.count - 1] + (uint64_t) page_size;
	}
	efree(offsets);
	raidkon_ufsr_blob_chunks_free(&chunks);

	return 1;
}

int raidkon_ufsr_buckets_plan_record_chunks(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	const char *first_page_prefix,
	size_t first_page_prefix_len,
	char **records,
	int record_count,
	int *record_lens,
	raidkon_ufsr_blob_chunks_t *out_chunks
)
{
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	int header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);
	int cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);
	int first_cap = page_size - header_size - (int) first_page_prefix_len;
	int cont_cap = page_size - cont_header;
	int max_record = 0;
	int i;
	smart_str current = {0};
	int capacity = first_cap;
	int cap = 4;

	memset(out_chunks, 0, sizeof(*out_chunks));
	out_chunks->chunks = ecalloc((size_t) cap, sizeof(char *));
	out_chunks->lens = ecalloc((size_t) cap, sizeof(size_t));
	out_chunks->count = 0;

	for (i = 0; i < record_count; i++) {
		if (record_lens[i] > max_record) {
			max_record = record_lens[i];
		}
	}
	if (max_record > cont_cap) {
		raidkon_ufsr_throw_runtime("directory child record exceeds page capacity");

		return 0;
	}

	for (i = 0; i < record_count; i++) {
		int rec_len = record_lens[i];
		int current_len;

		if (rec_len == 0) {
			continue;
		}
		current_len = current.s != NULL ? (int) ZSTR_LEN(current.s) : 0;
		if (current_len + rec_len > capacity) {
			if (current_len > 0) {
				raidkon_ufsr_blob_chunks_push(
					out_chunks, ZSTR_VAL(current.s), (size_t) current_len, &cap
				);
			}
			smart_str_free(&current);
			smart_str_appendl(&current, records[i], rec_len);
			capacity = cont_cap;
			continue;
		}
		smart_str_appendl(&current, records[i], rec_len);
	}
	if (current.s != NULL && ZSTR_LEN(current.s) > 0) {
		raidkon_ufsr_blob_chunks_push(out_chunks, ZSTR_VAL(current.s), ZSTR_LEN(current.s), &cap);
	}
	smart_str_free(&current);
	if (out_chunks->count == 0) {
		raidkon_ufsr_blob_chunks_push(out_chunks, "", 0, &cap);
	}

	return 1;
}

uint64_t raidkon_ufsr_buckets_packed_chain_children_end_offset(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	uint64_t page_offset,
	int first_page_prefix_len,
	raidkon_ufsr_blob_chunks_t *record_chunks
)
{
	int header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);

	if (record_chunks->count == 0
		|| (record_chunks->count == 1 && record_chunks->lens[0] == 0)) {
		return page_offset + (uint64_t) header_size + (uint64_t) first_page_prefix_len;
	}
	{
		int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
		int last_idx = record_chunks->count - 1;
		size_t last_len = record_chunks->lens[last_idx];

		if (last_idx == 0) {
			return page_offset + (uint64_t) header_size + (uint64_t) first_page_prefix_len + last_len;
		}
		{
			uint64_t last_page_offset = page_offset + (uint64_t) last_idx * (uint64_t) page_size;
			int cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);

			return last_page_offset + (uint64_t) cont_header + last_len;
		}
	}
}

bool raidkon_ufsr_buckets_write_record_chain_sequential(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	uint64_t cursor,
	const char *first_page_prefix,
	size_t first_page_prefix_len,
	char **records,
	int record_count,
	int *record_lens,
	uint64_t *out_start,
	uint64_t *out_end
)
{
	raidkon_ufsr_blob_chunks_t blob_chunks;
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	uint64_t *offsets;
	int i;

	if (!raidkon_ufsr_buckets_plan_record_chunks(
		clusters, page_type, cluster_type, first_page_prefix, first_page_prefix_len,
		records, record_count, record_lens, &blob_chunks
	)) {
		return 0;
	}
	offsets = ecalloc(blob_chunks.count, sizeof(uint64_t));
	offsets[0] = cursor;
	for (i = 1; i < blob_chunks.count; i++) {
		offsets[i] = offsets[i - 1] + (uint64_t) page_size;
	}
	if (!raidkon_ufsr_encode_chain(
		img, clusters, page_type, cluster_type, offsets, blob_chunks.count,
		&blob_chunks, first_page_prefix, first_page_prefix_len
	)) {
		efree(offsets);
		raidkon_ufsr_blob_chunks_free(&blob_chunks);

		return 0;
	}
	if (out_start) {
		*out_start = cursor;
	}
	if (out_end) {
		*out_end = offsets[blob_chunks.count - 1] + (uint64_t) page_size;
	}
	efree(offsets);
	raidkon_ufsr_blob_chunks_free(&blob_chunks);

	return 1;
}

static int raidkon_ufsr_collect_continuation_offsets(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	uint64_t **out_offsets,
	int *out_count
)
{
	uint64_t *offsets = NULL;
	int count = 0;
	int cap = 4;
	uint64_t cursor;
	raidkon_ufsr_page_view_t page;

	if (!raidkon_ufsr_page_read(img, clusters, index_page_offset, -1, -1, &page)) {
		return 0;
	}
	cursor = page.next_offset;
	while (cursor != 0) {
		if (count >= cap) {
			cap *= 2;
			offsets = erealloc(offsets, cap * sizeof(uint64_t));
		}
		offsets[count++] = cursor;
		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		cursor = page.next_offset;
	}
	*out_offsets = offsets;
	*out_count = count;

	return 1;
}

bool raidkon_ufsr_buckets_read_all(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	int count,
	raidkon_ufsr_bucket_entry_t *out
)
{
	uint64_t cursor = index_page_offset;
	bool first = 1;
	int bucket_index = 0;

	while (cursor != 0 && bucket_index < count) {
		raidkon_ufsr_page_view_t page;
		int region_start;
		int region_bytes;
		int offset;
		int region_end;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		region_start = first ? page.content_offset + RAIDKON_UFSR_INDEX_HEADER_SIZE : page.content_offset;
		region_bytes = first ? page.content_size - RAIDKON_UFSR_INDEX_HEADER_SIZE : page.content_size;
		first = 0;
		offset = region_start;
		region_end = region_start + region_bytes;
		while (offset + RAIDKON_UFSR_BUCKET_SIZE <= region_end && bucket_index < count) {
			zend_string *raw = raidkon_ufsr_image_read(img, offset, RAIDKON_UFSR_BUCKET_SIZE);

			out[bucket_index].hash = raidkon_ufsr_wire_u64le(ZSTR_VAL(raw), ZSTR_LEN(raw), 0);
			out[bucket_index].record_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(raw), ZSTR_LEN(raw), 8);
			zend_string_release(raw);
			offset += RAIDKON_UFSR_BUCKET_SIZE;
			bucket_index++;
		}
		cursor = page.next_offset;
	}

	return bucket_index == count;
}

int raidkon_ufsr_buckets_data_byte_offset(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	int data_byte_offset
)
{
	uint64_t cursor = index_page_offset;
	bool first = 1;
	int remaining = data_byte_offset;

	while (1) {
		raidkon_ufsr_page_view_t page;
		int region_start;
		int region_bytes;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			return -1;
		}
		region_start = first ? page.content_offset + RAIDKON_UFSR_INDEX_HEADER_SIZE : page.content_offset;
		region_bytes = first ? page.content_size - RAIDKON_UFSR_INDEX_HEADER_SIZE : page.content_size;
		first = 0;
		if (remaining < region_bytes) {
			return region_start + remaining;
		}
		remaining -= region_bytes;
		if (page.next_offset == 0) {
			return -1;
		}
		cursor = page.next_offset;
	}
}

bool raidkon_ufsr_buckets_read_at(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	int bucket_index,
	raidkon_ufsr_bucket_entry_t *out
)
{
	int abs;
	zend_string *raw;

	abs = raidkon_ufsr_buckets_data_byte_offset(
		img, clusters, index_page_offset, bucket_index * RAIDKON_UFSR_BUCKET_SIZE
	);
	if (abs < 0) {
		return 0;
	}
	raw = raidkon_ufsr_image_read(img, abs, RAIDKON_UFSR_BUCKET_SIZE);
	if (ZSTR_LEN(raw) < RAIDKON_UFSR_BUCKET_SIZE) {
		zend_string_release(raw);

		return 0;
	}
	out->hash = raidkon_ufsr_wire_u64le(ZSTR_VAL(raw), ZSTR_LEN(raw), 0);
	out->record_offset = raidkon_ufsr_wire_u64le(ZSTR_VAL(raw), ZSTR_LEN(raw), 8);
	zend_string_release(raw);

	return 1;
}

bool raidkon_ufsr_buckets_write_all(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t index_page_offset,
	raidkon_ufsr_bucket_entry_t *buckets,
	int bucket_count
)
{
	raidkon_ufsr_page_view_t first_page;
	smart_str blob = {0};
	// chunks не инициализировалась: если split_blob не дошёл до присваивания
	// (или вернул раньше), need_pages читался из мусора стека, и следующий
	// цикл падал на NULL+0x10.
	raidkon_ufsr_blob_chunks_t chunks = {NULL, NULL, 0};

	if (!img || !clusters || !superblock || !buckets) {
		return 0;
	}
	zend_string *header_prefix;
	uint64_t *old_continuations = NULL;
	int old_count = 0;
	int page_type = RAIDKON_UFSR_PAGE_TYPE_FILE;
	int cluster_type;
	int page_size;
	int header_size;
	int cont_header;
	int first_cap;
	int cont_cap;
	uint64_t *offsets = NULL;
	int offset_count = 0;
	int offset_cap = 4;
	int need_pages;
	int have_pages;
	int i;

	for (i = 0; i < bucket_count; i++) {
		zend_string *h = raidkon_ufsr_wire_pack_u64le(buckets[i].hash);
		zend_string *r = raidkon_ufsr_wire_pack_u64le(buckets[i].record_offset);

		smart_str_appendl(&blob, ZSTR_VAL(h), ZSTR_LEN(h));
		smart_str_appendl(&blob, ZSTR_VAL(r), ZSTR_LEN(r));
		zend_string_release(h);
		zend_string_release(r);
	}
	smart_str_0(&blob);

	if (!raidkon_ufsr_page_read(img, clusters, index_page_offset, -1, -1, &first_page)) {
		smart_str_free(&blob);

		return 0;
	}
	header_prefix = raidkon_ufsr_image_read(img, first_page.content_offset, RAIDKON_UFSR_INDEX_HEADER_SIZE);
	raidkon_ufsr_collect_continuation_offsets(img, clusters, index_page_offset, &old_continuations, &old_count);

	cluster_type = first_page.cluster_type;
	page_size = first_page.page_size_bytes;
	header_size = raidkon_ufsr_page_header_size(page_type, clusters, false);
	cont_header = raidkon_ufsr_page_header_size(page_type, clusters, true);
	first_cap = page_size - header_size - RAIDKON_UFSR_INDEX_HEADER_SIZE;
	cont_cap = page_size - cont_header;
	// Отрицательная ёмкость означает, что заголовок страницы не помещается в
	// неё: разбивать некуда. Раньше это давало take = 0 и бесконечный цикл в
	// split_blob — аллокации до OOM и падение.
	if (first_cap <= 0 || cont_cap <= 0) {
		smart_str_free(&blob);
		if (old_continuations) {
			efree(old_continuations);
		}

		return 0;
	}
	// Пустой индекс: удалили последнюю запись, и bucket_count == 0. Тогда
	// smart_str_0 не создаёт строку — blob.s остаётся NULL, а ZSTR_VAL(NULL)
	// разыменовывает NULL (поле val на смещении 0x10). Отсюда SIGSEGV в
	// unlink последнего файла.
	chunks = raidkon_ufsr_split_blob(
		blob.s ? ZSTR_VAL(blob.s) : "",
		blob.s ? ZSTR_LEN(blob.s) : 0,
		first_cap, cont_cap
	);
	need_pages = chunks.count;
	have_pages = 1 + old_count;

	offsets = ecalloc(offset_cap, sizeof(uint64_t));
	offsets[offset_count++] = index_page_offset;

	if (need_pages > have_pages) {
		uint64_t last_offset;
		raidkon_ufsr_page_view_t last_page;

		for (i = 1; i < have_pages; i++) {
			// have_pages = 1 + old_count, но old_continuations заполняется
			// только при успехе collect_continuation_offsets. Без проверки
			// читается NULL[i-1].
			if (!old_continuations || i - 1 >= old_count) {
				goto fail;
			}
			if (offset_count >= offset_cap) {
				offset_cap *= 2;
				offsets = erealloc(offsets, offset_cap * sizeof(uint64_t));
			}
			offsets[offset_count++] = old_continuations[i - 1];
		}
		last_offset = offsets[offset_count - 1];
		if (!raidkon_ufsr_page_read(img, clusters, last_offset, -1, -1, &last_page)) {
			goto fail;
		}
		for (i = 0; i < need_pages - have_pages; i++) {
			uint64_t new_page_offset = last_offset + (uint64_t) last_page.page_size_bytes;

			if (new_page_offset + (uint64_t) last_page.page_size_bytes > superblock->size) {
				if (!raidkon_ufsr_freelist_grow_image(img, clusters, superblock, "file", last_page.page_size_bytes)) {
					goto fail;
				}
			}
			if (offset_count >= offset_cap) {
				offset_cap *= 2;
				offsets = erealloc(offsets, offset_cap * sizeof(uint64_t));
			}
			offsets[offset_count++] = new_page_offset;
			last_offset = new_page_offset;
			if (!raidkon_ufsr_page_read(img, clusters, last_offset, -1, -1, &last_page)) {
				goto fail;
			}
		}
	} else if (need_pages <= old_count) {
		for (i = 1; i < need_pages; i++) {
			if (offset_count >= offset_cap) {
				offset_cap *= 2;
				offsets = erealloc(offsets, offset_cap * sizeof(uint64_t));
			}
			offsets[offset_count++] = old_continuations[i - 1];
		}
		for (i = need_pages - 1; i < old_count; i++) {
			uint64_t off = old_continuations[i];
			raidkon_ufsr_page_view_t page;

			if (!raidkon_ufsr_page_read(img, clusters, off, -1, -1, &page)) {
				continue;
			}
			raidkon_ufsr_freelist_append_range(
				img, clusters, superblock, "file", off, off + (uint64_t) page.page_size_bytes
			);
		}
	} else {
		for (i = 1; i < need_pages; i++) {
			if (offset_count >= offset_cap) {
				offset_cap *= 2;
				offsets = erealloc(offsets, offset_cap * sizeof(uint64_t));
			}
			offsets[offset_count++] = old_continuations[i - 1];
		}
	}

	if (!raidkon_ufsr_encode_chain(
		img, clusters, page_type, cluster_type, offsets, offset_count, &chunks,
		ZSTR_VAL(header_prefix), ZSTR_LEN(header_prefix)
	)) {
		goto fail;
	}

	zend_string_release(header_prefix);
	smart_str_free(&blob);
	raidkon_ufsr_blob_chunks_free(&chunks);
	efree(offsets);
	if (old_continuations) {
		efree(old_continuations);
	}

	return 1;

fail:
	zend_string_release(header_prefix);
	smart_str_free(&blob);
	raidkon_ufsr_blob_chunks_free(&chunks);
	if (offsets) {
		efree(offsets);
	}
	if (old_continuations) {
		efree(old_continuations);
	}

	return 0;
}
