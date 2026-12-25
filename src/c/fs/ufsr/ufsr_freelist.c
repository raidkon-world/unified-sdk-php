#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "main/php_streams.h"
#include "ext/standard/php_filestat.h"
#include "Zend/zend_smart_str.h"
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

typedef struct {
	uint64_t start;
	uint64_t end;
} raidkon_ufsr_range_t;

static uint64_t raidkon_ufsr_freelist_list_offset(const raidkon_ufsr_superblock_t *sb, const char *type)
{
	return type[0] == 'd' ? sb->free_dirs_cluster_offset : sb->free_files_cluster_offset;
}

static int raidkon_ufsr_freelist_read_ranges(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_cluster_offset,
	raidkon_ufsr_range_t **out_ranges,
	int *out_count
)
{
	raidkon_ufsr_range_t *ranges = NULL;
	int count = 0;
	int cap = 8;
	uint64_t cursor = free_cluster_offset;

	*out_ranges = NULL;
	*out_count = 0;
	ranges = ecalloc((size_t) cap, sizeof(raidkon_ufsr_range_t));
	while (cursor != 0) {
		raidkon_ufsr_page_view_t page;
		zend_string *content;
		int i;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		content = raidkon_ufsr_image_read(img, page.content_offset, page.content_size);
		for (i = 0; i + RAIDKON_UFSR_FREE_RANGE_SIZE <= (int) ZSTR_LEN(content); i += RAIDKON_UFSR_FREE_RANGE_SIZE) {
			uint64_t start = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), i);
			uint64_t end = raidkon_ufsr_wire_u64le(ZSTR_VAL(content), ZSTR_LEN(content), i + 8);

			if (start == 0 && end == 0) {
				continue;
			}
			if (start >= end) {
				continue;
			}
			if (count >= cap) {
				cap *= 2;
				ranges = erealloc(ranges, cap * sizeof(raidkon_ufsr_range_t));
			}
			ranges[count].start = start;
			ranges[count].end = end;
			count++;
		}
		zend_string_release(content);
		cursor = page.next_offset;
	}
	*out_ranges = ranges;
	*out_count = count;

	return 1;
}

static bool raidkon_ufsr_freelist_write_ranges(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_cluster_offset,
	raidkon_ufsr_range_t *ranges,
	int count
)
{
	smart_str blob = {0};
	int i;
	int page_type = RAIDKON_UFSR_PAGE_TYPE_FILE;
	int cluster_type = 0;
	int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, page_type, cluster_type);
	int max_pages = (int) (RAIDKON_UFSR_FREE_LIST_REGION_SIZE / (size_t) (page_size > 0 ? page_size : 1));
	int need_pages;
	uint64_t end;

	for (i = 0; i < count; i++) {
		zend_string *s = raidkon_ufsr_wire_pack_u64le(ranges[i].start);
		zend_string *e = raidkon_ufsr_wire_pack_u64le(ranges[i].end);

		smart_str_appendl(&blob, ZSTR_VAL(s), ZSTR_LEN(s));
		smart_str_appendl(&blob, ZSTR_VAL(e), ZSTR_LEN(e));
		zend_string_release(s);
		zend_string_release(e);
	}
	smart_str_0(&blob);
	need_pages = raidkon_ufsr_buckets_sequential_page_count(clusters, page_type, cluster_type, 0, (int) ZSTR_LEN(blob.s));
	if (need_pages > max_pages) {
		smart_str_free(&blob);
		raidkon_ufsr_throw_runtime("free list exceeds slot capacity");

		return 0;
	}
	if (!raidkon_ufsr_buckets_write_chain_sequential(
		img, clusters, page_type, cluster_type, free_cluster_offset,
		"", 0, ZSTR_VAL(blob.s), ZSTR_LEN(blob.s), NULL, &end
	)) {
		smart_str_free(&blob);

		return 0;
	}
	smart_str_free(&blob);

	return 1;
}

bool raidkon_ufsr_freelist_read(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_cluster_offset,
	raidkon_ufsr_free_range_t **out_ranges,
	int *out_count
)
{
	raidkon_ufsr_range_t *ranges = NULL;
	int count = 0;
	int i;

	*out_ranges = NULL;
	*out_count = 0;
	if (!raidkon_ufsr_freelist_read_ranges(img, clusters, free_cluster_offset, &ranges, &count)) {
		return 0;
	}
	if (count > 0) {
		raidkon_ufsr_free_range_t *out = safe_emalloc((size_t) count, sizeof(raidkon_ufsr_free_range_t), 0);

		for (i = 0; i < count; i++) {
			out[i].start = ranges[i].start;
			out[i].end = ranges[i].end;
		}
		*out_ranges = out;
	}
	if (ranges) {
		efree(ranges);
	}
	*out_count = count;

	return 1;
}

bool raidkon_ufsr_freelist_write(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_cluster_offset,
	raidkon_ufsr_free_range_t *ranges,
	int count
)
{
	raidkon_ufsr_range_t *converted = NULL;
	bool ok;
	int i;

	if (count > 0) {
		converted = safe_emalloc((size_t) count, sizeof(raidkon_ufsr_range_t), 0);
		for (i = 0; i < count; i++) {
			converted[i].start = ranges[i].start;
			converted[i].end = ranges[i].end;
		}
	}
	ok = raidkon_ufsr_freelist_write_ranges(img, clusters, free_cluster_offset, converted, count);
	if (converted) {
		efree(converted);
	}

	return ok;
}

bool raidkon_ufsr_freelist_append_range(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	uint64_t start,
	uint64_t end
)
{
	uint64_t list_offset = raidkon_ufsr_freelist_list_offset(superblock, type);
	raidkon_ufsr_range_t *ranges = NULL;
	int count = 0;

	(void) superblock;
	raidkon_ufsr_freelist_read_ranges(img, clusters, list_offset, &ranges, &count);
	ranges = erealloc(ranges, (count + 1) * sizeof(raidkon_ufsr_range_t));
	ranges[count].start = start;
	ranges[count].end = end;
	count++;
	if (!raidkon_ufsr_freelist_write_ranges(img, clusters, list_offset, ranges, count)) {
		efree(ranges);

		return 0;
	}
	efree(ranges);

	return 1;
}

uint64_t raidkon_ufsr_freelist_total_free_bytes(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_superblock_t *superblock
)
{
	uint64_t total = 0;
	const char *types[2] = {"dir", "file"};
	int t;

	for (t = 0; t < 2; t++) {
		raidkon_ufsr_range_t *ranges = NULL;
		int count = 0;
		int i;
		uint64_t list_offset = raidkon_ufsr_freelist_list_offset(superblock, types[t]);

		raidkon_ufsr_freelist_read_ranges(img, clusters, list_offset, &ranges, &count);
		for (i = 0; i < count; i++) {
			total += ranges[i].end - ranges[i].start;
		}
		if (ranges) {
			efree(ranges);
		}
	}

	return total;
}

zend_string *raidkon_ufsr_sidecar_base_path(raidkon_ufsr_image_object *img)
{
	const char *path = ZSTR_VAL(img->path);
	size_t len = ZSTR_LEN(img->path);

	while (len > 0 && path[len - 1] == '/') {
		len--;
	}
	for (size_t i = len; i > 0; i--) {
		if (path[i - 1] == '/') {
			return zend_string_init(path, i - 1, 0);
		}
	}

	return zend_string_init(path, len, 0);
}

static bool raidkon_ufsr_overlaps_reserved(uint64_t start, uint64_t length, raidkon_ufsr_range_t *reserved, int reserved_count)
{
	uint64_t end = start + length;
	int i;

	for (i = 0; i < reserved_count; i++) {
		if (start < reserved[i].end && end > reserved[i].start) {
			return 1;
		}
	}

	return 0;
}

bool raidkon_ufsr_sidecar_overlaps_reserved(uint64_t start, uint64_t length, raidkon_ufsr_free_range_t *reserved, int reserved_count)
{
	uint64_t end = start + length;
	int i;

	for (i = 0; i < reserved_count; i++) {
		if (start < reserved[i].end && end > reserved[i].start) {
			return 1;
		}
	}

	return 0;
}

static int raidkon_ufsr_sidecar_reserved_prefixes_ranges(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	raidkon_ufsr_range_t **out,
	int *out_count
)
{
	zval func, pattern_zv, ret;
	zend_string *base = raidkon_ufsr_sidecar_base_path(img);
	smart_str pattern = {0};
	raidkon_ufsr_range_t *reserved = NULL;
	int count = 0;
	int cap = 4;

	smart_str_appendl(&pattern, ZSTR_VAL(base), ZSTR_LEN(base));
	smart_str_appendl(&pattern, ".freelist.", sizeof(".freelist.") - 1);
	smart_str_appendl(&pattern, lock_type, strlen(lock_type));
	smart_str_appendl(&pattern, ".*.lock", sizeof(".*.lock") - 1);
	smart_str_0(&pattern);
	zend_string_release(base);

	ZVAL_STRING(&func, "glob");
	// Строку из smart_str отдаём zval-у и обнуляем указатель smart_str:
	// иначе её освобождают дважды — zval_ptr_dtor(&pattern_zv) и
	// smart_str_free(&pattern). Это use-after-free, из-за которого Zend
	// падал с zend_mm_heap corrupted на записи файла больше страницы.
	ZVAL_STR(&pattern_zv, pattern.s);
	pattern.s = NULL;
	ZVAL_UNDEF(&ret);
	if (call_user_function(CG(function_table), NULL, &func, &ret, 1, &pattern_zv) != SUCCESS || Z_TYPE(ret) != IS_ARRAY) {
		zval_ptr_dtor(&func);
		zval_ptr_dtor(&pattern_zv);
		smart_str_free(&pattern);
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		*out = NULL;
		*out_count = 0;

		return 1;
	}
	{
		zval *item;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL(ret), item) {
			zend_string *path;
			php_stream *fh;
			char buf[8];
			size_t got;
			uint64_t start;
			uint64_t len = 0;

			if (Z_TYPE_P(item) != IS_STRING) {
				continue;
			}
			path = Z_STR_P(item);
			{
				const char *p = ZSTR_VAL(path);
				size_t plen = ZSTR_LEN(path);
				const char *marker = ".freelist.";
				const char *found = NULL;
				size_t mlen = strlen(marker);

				for (size_t i = 0; i + mlen <= plen; i++) {
					if (memcmp(p + i, marker, mlen) == 0) {
						found = p + i + mlen;
						break;
					}
				}
				if (!found) {
					continue;
				}
				start = (uint64_t) strtol(found, NULL, 10);
			}
			fh = raidkon_ufsr_open_host_file(ZSTR_VAL(path), "rb");
			if (!fh) {
				continue;
			}
			got = php_stream_read(fh, buf, 8);
			php_stream_close(fh);
			if (got >= 8) {
				len = raidkon_ufsr_wire_u64le(buf, got, 0);
			}
			if (len > 0) {
				if (count >= cap) {
					cap *= 2;
					reserved = erealloc(reserved, cap * sizeof(raidkon_ufsr_range_t));
				}
				reserved[count].start = start;
				reserved[count].end = start + len;
				count++;
			}
		} ZEND_HASH_FOREACH_END();
	}
	zval_ptr_dtor(&func);
	zval_ptr_dtor(&pattern_zv);
	smart_str_free(&pattern);
	if (Z_TYPE(ret) != IS_UNDEF) {
		zval_ptr_dtor(&ret);
	}
	*out = reserved;
	*out_count = count;

	return 1;
}

bool raidkon_ufsr_sidecar_reserved_prefixes(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	raidkon_ufsr_free_range_t **out,
	int *out_count
)
{
	raidkon_ufsr_range_t *ranges = NULL;
	int count = 0;
	int i;

	*out = NULL;
	*out_count = 0;
	if (!raidkon_ufsr_sidecar_reserved_prefixes_ranges(img, lock_type, &ranges, &count)) {
		return 0;
	}
	if (count > 0) {
		raidkon_ufsr_free_range_t *converted = safe_emalloc((size_t) count, sizeof(raidkon_ufsr_free_range_t), 0);

		for (i = 0; i < count; i++) {
			converted[i].start = ranges[i].start;
			converted[i].end = ranges[i].end;
		}
		*out = converted;
	}
	if (ranges) {
		efree(ranges);
	}
	*out_count = count;

	return 1;
}

zend_string *raidkon_ufsr_sidecar_dirent_lock_path(raidkon_ufsr_image_object *img, uint64_t parent_offset)
{
	smart_str path = {0};

	smart_str_appendl(&path, ZSTR_VAL(img->path), ZSTR_LEN(img->path));
	smart_str_appendl(&path, ".dirent.", sizeof(".dirent.") - 1);
	smart_str_append_long(&path, (zend_long) parent_offset);
	smart_str_appendl(&path, ".lock", sizeof(".lock") - 1);
	smart_str_0(&path);

	return path.s;
}

zend_string *raidkon_ufsr_sidecar_freelist_lock_path(raidkon_ufsr_image_object *img, const char *lock_type, uint64_t range_start)
{
	smart_str path = {0};

	smart_str_appendl(&path, ZSTR_VAL(img->path), ZSTR_LEN(img->path));
	smart_str_appendl(&path, ".freelist.", sizeof(".freelist.") - 1);
	smart_str_appendl(&path, lock_type, strlen(lock_type));
	smart_str_appendc(&path, '.');
	smart_str_append_long(&path, (zend_long) range_start);
	smart_str_appendl(&path, ".lock", sizeof(".lock") - 1);
	smart_str_0(&path);

	return path.s;
}

static bool raidkon_ufsr_acquire_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset, int attempts);
static void raidkon_ufsr_release_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset);
static bool raidkon_ufsr_acquire_freelist_lock(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	uint64_t range_start,
	uint64_t reserved_bytes,
	int attempts
);

bool raidkon_ufsr_sidecar_acquire_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset, int attempts)
{
	return raidkon_ufsr_acquire_dirent_lock(img, parent_offset, attempts);
}

void raidkon_ufsr_sidecar_release_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset)
{
	raidkon_ufsr_release_dirent_lock(img, parent_offset);
}

bool raidkon_ufsr_sidecar_acquire_freelist_lock(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	uint64_t range_start,
	uint64_t reserved_bytes,
	int attempts
)
{
	return raidkon_ufsr_acquire_freelist_lock(img, lock_type, range_start, reserved_bytes, attempts);
}

void raidkon_ufsr_sidecar_release_freelist_lock(raidkon_ufsr_image_object *img, const char *lock_type, uint64_t range_start)
{
	zend_string *path = raidkon_ufsr_sidecar_freelist_lock_path(img, lock_type, range_start);

	unlink(ZSTR_VAL(path));
	zend_string_release(path);
}

static bool raidkon_ufsr_acquire_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset, int attempts)
{
	smart_str path = {0};
	int i;

	smart_str_appendl(&path, ZSTR_VAL(img->path), ZSTR_LEN(img->path));
	smart_str_appendl(&path, ".dirent.", sizeof(".dirent.") - 1);
	smart_str_append_long(&path, (zend_long) parent_offset);
	smart_str_appendl(&path, ".lock", sizeof(".lock") - 1);
	smart_str_0(&path);
	for (i = 0; i < attempts; i++) {
		php_stream *fh = raidkon_ufsr_open_host_file(ZSTR_VAL(path.s), "c+b");

		if (!fh) {
			usleep(50000);
			continue;
		}
		if (php_stream_lock(fh, LOCK_EX | LOCK_NB) == 0) {
			php_stream_close(fh);
			smart_str_free(&path);

			return 1;
		}
		php_stream_close(fh);
		usleep((useconds_t)(50000 * (1 << (i < 6 ? i : 6))));
	}
	smart_str_free(&path);

	return 0;
}

static void raidkon_ufsr_release_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset)
{
	smart_str path = {0};

	smart_str_appendl(&path, ZSTR_VAL(img->path), ZSTR_LEN(img->path));
	smart_str_appendl(&path, ".dirent.", sizeof(".dirent.") - 1);
	smart_str_append_long(&path, (zend_long) parent_offset);
	smart_str_appendl(&path, ".lock", sizeof(".lock") - 1);
	smart_str_0(&path);
	unlink(ZSTR_VAL(path.s));
	smart_str_free(&path);
}

static bool raidkon_ufsr_acquire_freelist_lock(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	uint64_t range_start,
	uint64_t reserved_bytes,
	int attempts
)
{
	smart_str path = {0};
	int i;

	smart_str_appendl(&path, ZSTR_VAL(img->path), ZSTR_LEN(img->path));
	smart_str_appendl(&path, ".freelist.", sizeof(".freelist.") - 1);
	smart_str_appendl(&path, lock_type, strlen(lock_type));
	smart_str_appendc(&path, '.');
	smart_str_append_long(&path, (zend_long) range_start);
	smart_str_appendl(&path, ".lock", sizeof(".lock") - 1);
	smart_str_0(&path);
	for (i = 0; i < attempts; i++) {
		php_stream *fh = raidkon_ufsr_open_host_file(ZSTR_VAL(path.s), "c+b");
		zend_off_t size;

		if (!fh) {
			usleep(50000);
			continue;
		}
		if (php_stream_lock(fh, LOCK_EX | LOCK_NB) != 0) {
			php_stream_close(fh);
			usleep((useconds_t)(50000 * (1 << (i < 6 ? i : 6))));
			continue;
		}
		// Реальный размер файла, а не позиция в потоке: после открытия в
		// "c+b" позиция всегда 0, и проверка «диапазон уже занят» не
		// срабатывала. Из-за этого каждый вызов allocate отдавал одно и то
		// же смещение — страницы цепочки писались поверх друг друга, и
		// файл больше страницы читался как пустой.
		{
			php_stream_statbuf ss;

			if (php_stream_stat(fh, &ss) == 0) {
				size = (zend_off_t) ss.sb.st_size;
			} else {
				size = 0;
			}
		}
		if (size > 0) {
			php_stream_lock(fh, LOCK_UN);
			php_stream_close(fh);
			usleep(50000);
			continue;
		}
		{
			zend_string *packed = raidkon_ufsr_wire_pack_u64le(reserved_bytes);

			php_stream_write(fh, ZSTR_VAL(packed), ZSTR_LEN(packed));
			zend_string_release(packed);
			php_stream_flush(fh);
		}
		php_stream_lock(fh, LOCK_UN);
		php_stream_close(fh);
		smart_str_free(&path);

		return 1;
	}
	smart_str_free(&path);

	return 0;
}

bool raidkon_ufsr_freelist_grow_image(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	int need_bytes
)
{
	int attempt;

	for (attempt = 0; attempt < 40; attempt++) {
		if (raidkon_ufsr_image_flock(img, LOCK_EX | LOCK_NB)) {
			raidkon_ufsr_superblock_t current;
			uint64_t old_size;
			uint64_t new_size;

			if (!raidkon_ufsr_superblock_read(img, &current)) {
				raidkon_ufsr_image_flock(img, LOCK_UN);

				return 0;
			}
			old_size = current.size;
			new_size = (uint64_t) ((double) old_size * 1.3);
			if (new_size < old_size + (uint64_t) need_bytes + 4096) {
				new_size = old_size + (uint64_t) need_bytes + 4096;
			}
			if (new_size <= old_size) {
				new_size = old_size + (uint64_t) need_bytes + 4096;
			}
			if (!raidkon_ufsr_image_truncate(img, (int64_t) new_size)) {
				raidkon_ufsr_image_flock(img, LOCK_UN);

				return 0;
			}
			current.size = new_size;
			if (!raidkon_ufsr_superblock_write(img, &current)) {
				raidkon_ufsr_image_flock(img, LOCK_UN);

				return 0;
			}
			*superblock = current;
			raidkon_ufsr_freelist_append_range(img, clusters, superblock, type, old_size, new_size);
			raidkon_ufsr_sidecar_cleanup_locks(img, clusters, superblock);
			raidkon_ufsr_image_flock(img, LOCK_UN);
			raidkon_ufsr_image_sync(img);

			return 1;
		}
		usleep((useconds_t)(50000 * (1 << (attempt < 6 ? attempt : 6))));
	}
	raidkon_ufsr_throw_runtime("cannot grow UFSR image");

	return 0;
}

static uint64_t raidkon_ufsr_freelist_try_allocate(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_superblock_t *superblock,
	const char *type,
	int need_bytes
)
{
	const char *lock_type = type[0] == 'd' ? "dir" : "files";
	uint64_t list_offset = raidkon_ufsr_freelist_list_offset(superblock, type);
	raidkon_ufsr_range_t *ranges = NULL;
	raidkon_ufsr_range_t *reserved = NULL;
	int range_count = 0;
	int reserved_count = 0;
	int i;

	raidkon_ufsr_freelist_read_ranges(img, clusters, list_offset, &ranges, &range_count);
	raidkon_ufsr_sidecar_reserved_prefixes_ranges(img, lock_type, &reserved, &reserved_count);
	for (i = 0; i < range_count; i++) {
		uint64_t len = ranges[i].end - ranges[i].start;

		if (len < (uint64_t) need_bytes) {
			continue;
		}
		if (raidkon_ufsr_overlaps_reserved(ranges[i].start, (uint64_t) need_bytes, reserved, reserved_count)) {
			continue;
		}
		if (!raidkon_ufsr_acquire_freelist_lock(img, lock_type, ranges[i].start, (uint64_t) need_bytes, 40)) {
			continue;
		}
		{
			uint64_t result = ranges[i].start;
			uint64_t taken_end = result + (uint64_t) need_bytes;

			// Диапазон отдаётся вызывающему — значит он больше не свободен.
			// Раньше список не менялся: учёт занятости держался на
			// sidecar-локах, а их удаляет sidecar_cleanup_locks после каждой
			// мутации. В результате каждый allocate внутри одной пачки
			// страниц отдавал одно и то же смещение: страницы цепочки
			// писались поверх друг друга, и файл больше страницы читался
			// как пустой.
			//
			// Хвост диапазона возвращается в список, если он остался.
			if (taken_end < ranges[i].end) {
				ranges[i].start = taken_end;
			} else {
				for (int k = i; k + 1 < range_count; k++) {
					ranges[k] = ranges[k + 1];
				}
				range_count--;
			}
			if (!raidkon_ufsr_freelist_write_ranges(img, clusters, list_offset, ranges, range_count)) {
				if (ranges) {
					efree(ranges);
				}
				if (reserved) {
					efree(reserved);
				}

				return 0;
			}
			if (ranges) {
				efree(ranges);
			}
			if (reserved) {
				efree(reserved);
			}

			return result;
		}
	}
	if (ranges) {
		efree(ranges);
	}
	if (reserved) {
		efree(reserved);
	}

	return 0;
}

uint64_t raidkon_ufsr_freelist_allocate(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	int need_bytes
)
{
	int attempt;

	for (attempt = 0; attempt < 40; attempt++) {
		raidkon_ufsr_superblock_t sb;

		if (!raidkon_ufsr_superblock_read(img, &sb)) {
			return 0;
		}
		{
			uint64_t offset = raidkon_ufsr_freelist_try_allocate(img, clusters, &sb, type, need_bytes);

			if (offset != 0) {
				*superblock = sb;

				return offset;
			}
		}
		if (!raidkon_ufsr_freelist_grow_image(img, clusters, superblock, type, need_bytes)) {
			return 0;
		}
	}
	raidkon_ufsr_throw_runtime("cannot allocate UFSR range");

	return 0;
}

void raidkon_ufsr_freelist_release_chain(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t content_offset,
	int pages,
	int page_type,
	int cluster_type
)
{
	const char *type = page_type == RAIDKON_UFSR_PAGE_TYPE_DIR ? "dir" : "file";
	uint64_t cursor = content_offset;
	int i;

	for (i = 0; i < pages && cursor != 0; i++) {
		raidkon_ufsr_page_view_t page;

		if (!raidkon_ufsr_page_read(img, clusters, cursor, -1, -1, &page)) {
			break;
		}
		raidkon_ufsr_freelist_append_range(
			img, clusters, superblock, type, cursor, cursor + (uint64_t) page.page_size_bytes
		);
		cursor = page.next_offset;
	}
}

void raidkon_ufsr_sidecar_cleanup_locks(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock
)
{
	zval func, pattern_zv, ret;
	const char *patterns[2] = { ".freelist.*.lock", ".dirent.*.lock" };
	int p;

	(void) clusters;
	(void) superblock;

	/* Блокировку здесь НЕ берём и НЕ отпускаем.
	 *
	 * Функция вызывается из raidkon_ufsr_mutator_with_lock, где LOCK_EX уже
	 * удерживается на том же fd. flock на одном fd не вложенный: повторный
	 * LOCK_EX просто подтверждает удержание, а LOCK_UN в конце этой функции
	 * снимал блокировку, которую держал вызывающий. Следующая мутация уже не
	 * могла взять LOCK_EX с первой попытки и уходила в цикл ожидания
	 * (50 мс, 100 мс, …) — замер давал стабильные ~140 мс на каждый
	 * file_put_contents при fsync всего 0.7 мс.
	 *
	 * Сама уборка sidecar-локов ничего не пишет в образ: она только удаляет
	 * файлы .freelist.*.lock и .dirent.*.lock рядом с ним, поэтому
	 * эксклюзивная блокировка образа для неё не нужна — достаточно того, что
	 * её держит вызывающий. */
	ZVAL_STRING(&func, "glob");
	for (p = 0; p < 2; p++) {
		smart_str pat = {0};
		zval *item;

		smart_str_appendl(&pat, ZSTR_VAL(img->path), ZSTR_LEN(img->path));
		smart_str_appendl(&pat, patterns[p], strlen(patterns[p]));
		smart_str_0(&pat);
		ZVAL_STR(&pattern_zv, pat.s);
		ZVAL_UNDEF(&ret);
		if (call_user_function(CG(function_table), NULL, &func, &ret, 1, &pattern_zv) == SUCCESS
			&& Z_TYPE(ret) == IS_ARRAY) {
			ZEND_HASH_FOREACH_VAL(Z_ARRVAL(ret), item) {
				if (Z_TYPE_P(item) == IS_STRING) {
					unlink(Z_STRVAL_P(item));
				}
			} ZEND_HASH_FOREACH_END();
		}
		zval_ptr_dtor(&pattern_zv);
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
	}
	zval_ptr_dtor(&func);
}

bool raidkon_ufsr_directory_acquire_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset)
{
	if (!raidkon_ufsr_acquire_dirent_lock(img, parent_offset, 40)) {
		raidkon_ufsr_throw_runtime("dirent lock failed");

		return 0;
	}

	return 1;
}

void raidkon_ufsr_directory_release_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset)
{
	raidkon_ufsr_release_dirent_lock(img, parent_offset);
}
