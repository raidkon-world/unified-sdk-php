#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../spl/fs/fs.h"
#include "../../raidkon_php_compat.h"
#include "main/php_streams.h"
#include "Zend/zend_API.h"
#include "Zend/zend_smart_str.h"
#include "ext/standard/php_string.h"
#include <string.h>
#include <time.h>

static bool raidkon_ufsr_pack_random_bytes(unsigned char *buf, size_t len)
{
	php_stream *stream = php_stream_open_wrapper("/dev/urandom", "rb", 0, NULL);
	size_t got = 0;

	if (!stream) {
		return 0;
	}
	got = php_stream_read(stream, (char *) buf, len);
	php_stream_close(stream);

	return got == len;
}

typedef struct {
	zend_string *path;
	bool dir;
	int mode;
	int uid;
	int gid;
	uint64_t size;
	int pages;
	int cluster_type;
} raidkon_ufsr_pack_node_t;

typedef struct {
	raidkon_ufsr_pack_node_t *nodes;
	int count;
	int cap;
} raidkon_ufsr_pack_nodes_t;

static void raidkon_ufsr_pack_nodes_free(raidkon_ufsr_pack_nodes_t *list)
{
	int i;

	if (!list) {
		return;
	}
	for (i = 0; i < list->count; i++) {
		if (list->nodes[i].path) {
			zend_string_release(list->nodes[i].path);
		}
	}
	efree(list->nodes);
	list->nodes = NULL;
	list->count = 0;
	list->cap = 0;
}

static raidkon_ufsr_pack_node_t *raidkon_ufsr_pack_find(raidkon_ufsr_pack_nodes_t *list, zend_string *path)
{
	int i;

	for (i = 0; i < list->count; i++) {
		if (zend_string_equals(list->nodes[i].path, path)) {
			return &list->nodes[i];
		}
	}

	return NULL;
}

static bool raidkon_ufsr_pack_upsert(
	raidkon_ufsr_pack_nodes_t *list,
	zend_string *path,
	bool dir,
	int mode,
	int uid,
	int gid,
	uint64_t size
)
{
	raidkon_ufsr_pack_node_t *node = raidkon_ufsr_pack_find(list, path);

	if (node) {
		node->dir = dir;
		node->mode = mode;
		node->uid = uid;
		node->gid = gid;
		node->size = size;

		return 1;
	}
	if (list->count >= list->cap) {
		list->cap = list->cap < 8 ? 8 : list->cap * 2;
		list->nodes = erealloc(list->nodes, list->cap * sizeof(raidkon_ufsr_pack_node_t));
	}
	list->nodes[list->count].path = zend_string_copy(path);
	list->nodes[list->count].dir = dir;
	list->nodes[list->count].mode = mode;
	list->nodes[list->count].uid = uid;
	list->nodes[list->count].gid = gid;
	list->nodes[list->count].size = size;
	list->nodes[list->count].pages = 1;
	list->nodes[list->count].cluster_type = 0;
	list->count++;

	return 1;
}

static void raidkon_ufsr_pack_ensure_parent_dirs(raidkon_ufsr_pack_nodes_t *list, zend_string *path)
{
	zend_string *parent = raidkon_ufsr_internal_path_dirname(path);

	if (ZSTR_LEN(parent) == 0) {
		zend_string_release(parent);

		return;
	}
	if (!raidkon_ufsr_pack_find(list, parent)) {
		raidkon_ufsr_pack_ensure_parent_dirs(list, parent);
		raidkon_ufsr_pack_upsert(list, parent, 1, 0755, 0, 0, 0);
	}
	zend_string_release(parent);
}

static int raidkon_ufsr_pack_depth(zend_string *path)
{
	return raidkon_ufsr_internal_path_depth(path);
}

static int raidkon_ufsr_pack_cmp_paths(zend_string *a, zend_string *b)
{
	int da = raidkon_ufsr_pack_depth(a);
	int db = raidkon_ufsr_pack_depth(b);

	if (da != db) {
		return da < db ? -1 : 1;
	}

	return raidkon_zend_string_casecmp(a, b);
}

static void raidkon_ufsr_pack_sort_paths(raidkon_ufsr_pack_nodes_t *list, zend_string ***paths_ptr, int *count)
{
	int i;
	int n = list->count;
	zend_string **paths;

	*count = n;
	paths = ecalloc(n, sizeof(zend_string *));
	*paths_ptr = paths;
	for (i = 0; i < n; i++) {
		paths[i] = list->nodes[i].path;
	}
	for (i = 0; i < n - 1; i++) {
		int j;

		for (j = i + 1; j < n; j++) {
			if (raidkon_ufsr_pack_cmp_paths(paths[i], paths[j]) > 0) {
				zend_string *tmp = paths[i];

				paths[i] = paths[j];
				paths[j] = tmp;
			}
		}
	}
}

static bool raidkon_ufsr_pack_is_direct_child(zend_string *dir_path, zend_string *path)
{
	if (zend_string_equals(dir_path, path)) {
		return 0;
	}
	if (ZSTR_LEN(dir_path) == 0) {
		return strchr(ZSTR_VAL(path), '/') == NULL;
	}
	{
		size_t prefix_len = ZSTR_LEN(dir_path) + 1;

		if (ZSTR_LEN(path) <= prefix_len) {
			return 0;
		}
		if (strncmp(ZSTR_VAL(path), ZSTR_VAL(dir_path), ZSTR_LEN(dir_path)) != 0
			|| ZSTR_VAL(path)[ZSTR_LEN(dir_path)] != '/') {
			return 0;
		}

		return strchr(ZSTR_VAL(path) + prefix_len, '/') == NULL;
	}
}

static void raidkon_ufsr_pack_init_free_list_slots(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_dirs,
	uint64_t free_files
)
{
	zend_string *dir_page = raidkon_ufsr_page_encode_first(
		RAIDKON_UFSR_PAGE_TYPE_FILE, 0, clusters, 0, "", 0
	);
	zend_string *file_page = raidkon_ufsr_page_encode_first(
		RAIDKON_UFSR_PAGE_TYPE_FILE, 0, clusters, 0, "", 0
	);
	smart_str pad_dirs = {0};
	smart_str pad_files = {0};
	size_t pad_len;

	smart_str_appendl(&pad_dirs, ZSTR_VAL(dir_page), ZSTR_LEN(dir_page));
	pad_len = RAIDKON_UFSR_FREE_LIST_REGION_SIZE - ZSTR_LEN(dir_page);
	for (size_t i = 0; i < pad_len; i++) {
		smart_str_appendc(&pad_dirs, '\0');
	}
	smart_str_0(&pad_dirs);
	smart_str_appendl(&pad_files, ZSTR_VAL(file_page), ZSTR_LEN(file_page));
	pad_len = RAIDKON_UFSR_FREE_LIST_REGION_SIZE - ZSTR_LEN(file_page);
	for (size_t i = 0; i < pad_len; i++) {
		smart_str_appendc(&pad_files, '\0');
	}
	smart_str_0(&pad_files);
	raidkon_ufsr_image_write(img, (int) free_dirs, ZSTR_VAL(pad_dirs.s), ZSTR_LEN(pad_dirs.s));
	raidkon_ufsr_image_write(img, (int) free_files, ZSTR_VAL(pad_files.s), ZSTR_LEN(pad_files.s));
	smart_str_free(&pad_dirs);
	smart_str_free(&pad_files);
	zend_string_release(dir_page);
	zend_string_release(file_page);
}

static int raidkon_ufsr_pack_pick_dir_cluster_for_children(
	const raidkon_ufsr_clusters_t *clusters,
	int dir_header_size,
	int max_child_bytes,
	char **child_records,
	int *child_lens,
	int child_count
)
{
	int total_children = 0;
	int header_size = raidkon_ufsr_page_header_size(RAIDKON_UFSR_PAGE_TYPE_DIR, clusters, false);
	int cont_header = raidkon_ufsr_page_header_size(RAIDKON_UFSR_PAGE_TYPE_DIR, clusters, true);
	int last = clusters->dir_count - 1;
	int index;

	for (int i = 0; i < child_count; i++) {
		total_children += child_lens[i];
	}
	for (index = 0; index <= last; index++) {
		int page_size = raidkon_ufsr_clusters_page_size_bytes(clusters, RAIDKON_UFSR_PAGE_TYPE_DIR, index);
		int first_cap = page_size - header_size - dir_header_size;
		int cont_cap = page_size - cont_header;

		if (max_child_bytes <= cont_cap && (first_cap >= max_child_bytes || total_children == 0)) {
			return index;
		}
	}
	raidkon_ufsr_throw_runtime("directory children exceed cluster capacity");

	return 0;
}

static char *raidkon_ufsr_pack_dup_record(zend_string *encoded, int *out_len)
{
	size_t len = ZSTR_LEN(encoded);
	char *copy = emalloc(len + 1);

	memcpy(copy, ZSTR_VAL(encoded), len);
	copy[len] = '\0';
	*out_len = (int) len;

	return copy;
}

static bool raidkon_ufsr_pack_collect_entry(
	raidkon_ufsr_pack_nodes_t *list,
	zend_string *path,
	bool is_dir,
	int mode,
	int uid,
	int gid,
	uint64_t size_bytes
)
{
	zend_string *norm = raidkon_ufsr_internal_path_norm(path);

	if (ZSTR_LEN(norm) == 0) {
		zend_string_release(norm);

		return 1;
	}
	raidkon_ufsr_pack_ensure_parent_dirs(list, norm);
	raidkon_ufsr_pack_upsert(list, norm, is_dir, mode, uid, gid, is_dir ? 0 : size_bytes);
	zend_string_release(norm);

	return 1;
}

static bool raidkon_ufsr_pack_collect_entry_cb(
	zend_string *path,
	bool is_dir,
	int mode,
	int uid,
	int gid,
	uint64_t size_bytes,
	void *ctx
)
{
	return raidkon_ufsr_pack_collect_entry(
		(raidkon_ufsr_pack_nodes_t *) ctx, path, is_dir, mode, uid, gid, size_bytes
	);
}

static bool raidkon_ufsr_pack_collect_registry(zval *registry_zv, raidkon_ufsr_pack_nodes_t *list)
{
	if (Z_OBJCE_P(registry_zv) == raidkon_fs_registry_files_ce) {
		return raidkon_fs_registry_files_collect(
			Z_OBJ_P(registry_zv),
			raidkon_ufsr_pack_collect_entry_cb,
			list
		);
	}

	zval all_ret;

	ZVAL_UNDEF(&all_ret);
	raidkon_zend_call_method_with_0_params(Z_OBJ_P(registry_zv), Z_OBJCE_P(registry_zv), NULL, "all", &all_ret);
	if (EG(exception) || Z_TYPE(all_ret) != IS_ARRAY) {
		if (Z_TYPE(all_ret) != IS_UNDEF) {
			zval_ptr_dtor(&all_ret);
		}

		return 0;
	}
	{
		zval *entry_zv;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL(all_ret), entry_zv) {
			zval path_ret, mode_ret, uid_ret, gid_ret, size_ret, is_dir_ret;
			bool is_dir;

			if (Z_TYPE_P(entry_zv) != IS_OBJECT) {
				continue;
			}
			ZVAL_UNDEF(&path_ret);
			ZVAL_UNDEF(&mode_ret);
			ZVAL_UNDEF(&uid_ret);
			ZVAL_UNDEF(&gid_ret);
			ZVAL_UNDEF(&size_ret);
			ZVAL_UNDEF(&is_dir_ret);
			raidkon_zend_call_method_with_0_params(Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getPath", &path_ret);
			raidkon_zend_call_method_with_0_params(Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getMode", &mode_ret);
			raidkon_zend_call_method_with_0_params(Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getUid", &uid_ret);
			raidkon_zend_call_method_with_0_params(Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getGid", &gid_ret);
			raidkon_zend_call_method_with_0_params(Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "getSizeBytes", &size_ret);
			raidkon_zend_call_method_with_0_params(Z_OBJ_P(entry_zv), Z_OBJCE_P(entry_zv), NULL, "isDir", &is_dir_ret);
			if (Z_TYPE(path_ret) != IS_STRING) {
				if (Z_TYPE(path_ret) != IS_UNDEF) {
					zval_ptr_dtor(&path_ret);
				}
				if (Z_TYPE(mode_ret) != IS_UNDEF) {
					zval_ptr_dtor(&mode_ret);
				}
				if (Z_TYPE(uid_ret) != IS_UNDEF) {
					zval_ptr_dtor(&uid_ret);
				}
				if (Z_TYPE(gid_ret) != IS_UNDEF) {
					zval_ptr_dtor(&gid_ret);
				}
				if (Z_TYPE(size_ret) != IS_UNDEF) {
					zval_ptr_dtor(&size_ret);
				}
				if (Z_TYPE(is_dir_ret) != IS_UNDEF) {
					zval_ptr_dtor(&is_dir_ret);
				}
				continue;
			}
			is_dir = Z_TYPE(is_dir_ret) == IS_TRUE;
			if (!raidkon_ufsr_pack_collect_entry(
				list, Z_STR(path_ret), is_dir,
				(int) zval_get_long(&mode_ret),
				(int) zval_get_long(&uid_ret),
				(int) zval_get_long(&gid_ret),
				is_dir ? 0 : (uint64_t) zval_get_long(&size_ret)
			)) {
				zval_ptr_dtor(&path_ret);
				if (Z_TYPE(mode_ret) != IS_UNDEF) {
					zval_ptr_dtor(&mode_ret);
				}
				if (Z_TYPE(uid_ret) != IS_UNDEF) {
					zval_ptr_dtor(&uid_ret);
				}
				if (Z_TYPE(gid_ret) != IS_UNDEF) {
					zval_ptr_dtor(&gid_ret);
				}
				if (Z_TYPE(size_ret) != IS_UNDEF) {
					zval_ptr_dtor(&size_ret);
				}
				if (Z_TYPE(is_dir_ret) != IS_UNDEF) {
					zval_ptr_dtor(&is_dir_ret);
				}
				zval_ptr_dtor(&all_ret);

				return 0;
			}
			zval_ptr_dtor(&path_ret);
			if (Z_TYPE(mode_ret) != IS_UNDEF) {
				zval_ptr_dtor(&mode_ret);
			}
			if (Z_TYPE(uid_ret) != IS_UNDEF) {
				zval_ptr_dtor(&uid_ret);
			}
			if (Z_TYPE(gid_ret) != IS_UNDEF) {
				zval_ptr_dtor(&gid_ret);
			}
			if (Z_TYPE(size_ret) != IS_UNDEF) {
				zval_ptr_dtor(&size_ret);
			}
			if (Z_TYPE(is_dir_ret) != IS_UNDEF) {
				zval_ptr_dtor(&is_dir_ret);
			}
		} ZEND_HASH_FOREACH_END();
	}
	zval_ptr_dtor(&all_ret);

	return 1;
}

bool raidkon_ufsr_image_packer_pack(
	raidkon_ufsr_image_object *img,
	zval *registry_zv,
	raidkon_ufsr_superblock_t *out_superblock,
	raidkon_ufsr_clusters_t *out_clusters
)
{
	raidkon_ufsr_pack_nodes_t list = {NULL, 0, 0};
	zend_string *empty = ZSTR_EMPTY_ALLOC();
	zend_string **sorted_paths = NULL;
	int sorted_count = 0;
	uint64_t *page_offsets = NULL;
	uint64_t cursor;
	uint64_t free_dirs;
	uint64_t free_files;
	uint64_t path_hash_seed = 0;
	char seed_bytes[8];
	zend_string *clusters_raw;
	size_t clusters_len;
	int i;

	if (!img || !registry_zv || Z_TYPE_P(registry_zv) != IS_OBJECT) {
		return 0;
	}
	raidkon_ufsr_pack_upsert(&list, empty, 1, 0755, 0, 0, 0);
	zend_string_release(empty);
	if (!raidkon_ufsr_pack_collect_registry(registry_zv, &list)) {
		raidkon_ufsr_pack_nodes_free(&list);

		return 0;
	}
	if (!raidkon_ufsr_clusters_from_string(RAIDKON_UFSR_DEFAULT_CLUSTERS, strlen(RAIDKON_UFSR_DEFAULT_CLUSTERS), out_clusters)) {
		raidkon_ufsr_pack_nodes_free(&list);

		return 0;
	}
	if (raidkon_ufsr_pack_random_bytes(seed_bytes, 8)) {
		path_hash_seed = raidkon_ufsr_wire_u64le(seed_bytes, 8, 0);
	} else {
		path_hash_seed = (uint64_t) time(NULL);
	}
	clusters_raw = raidkon_ufsr_clusters_serialize(out_clusters);
	clusters_len = ZSTR_LEN(clusters_raw);
	free_dirs = RAIDKON_UFSR_CLUSTERS_OFFSET + clusters_len;
	free_files = free_dirs + RAIDKON_UFSR_FREE_LIST_REGION_SIZE;
	cursor = free_files + RAIDKON_UFSR_FREE_LIST_REGION_SIZE;
	page_offsets = ecalloc(list.count, sizeof(uint64_t));
	raidkon_ufsr_pack_sort_paths(&list, &sorted_paths, &sorted_count);

	for (i = 0; i < sorted_count; i++) {
		raidkon_ufsr_pack_node_t *node = raidkon_ufsr_pack_find(&list, sorted_paths[i]);

		if (!node) {
			continue;
		}
		if (node->dir) {
			char **child_records = NULL;
			int *child_lens = NULL;
			int child_count = 0;
			int child_cap = 4;
			int max_child = 0;
			zend_string *parent_path = sorted_paths[i];
			smart_str dir_prefix_placeholder = {0};
			smart_str dir_prefix = {0};
			raidkon_ufsr_blob_chunks_t chunks;
			uint64_t end_offset;
			uint64_t page_end;
			int cluster_type;
			int dir_header_size;
			int j;

			for (j = 0; j < list.count; j++) {
				if (!raidkon_ufsr_pack_is_direct_child(parent_path, list.nodes[j].path)) {
					continue;
				}
				{
					zend_string *name = raidkon_ufsr_internal_path_basename(list.nodes[j].path);
					int child_type = list.nodes[j].dir ? RAIDKON_UFSR_CHILD_TYPE_DIR : RAIDKON_UFSR_CHILD_TYPE_FILE;
					zend_string *encoded = raidkon_ufsr_child_encode(
						out_clusters, child_type, list.nodes[j].mode, list.nodes[j].uid, list.nodes[j].gid,
						name, list.nodes[j].size, 0, 1, 0, (int) time(NULL)
					);

					if (child_records == NULL || child_count >= child_cap) {
						child_cap = child_cap < 4 ? 4 : child_cap * 2;
						child_records = erealloc(child_records, child_cap * sizeof(char *));
						child_lens = erealloc(child_lens, child_cap * sizeof(int));
					}
					child_records[child_count] = raidkon_ufsr_pack_dup_record(encoded, &child_lens[child_count]);
					if (child_lens[child_count] > max_child) {
						max_child = child_lens[child_count];
					}
					child_count++;
					zend_string_release(encoded);
					zend_string_release(name);
				}
			}
			dir_header_size = 16 + (int) ZSTR_LEN(parent_path);
			cluster_type = raidkon_ufsr_pack_pick_dir_cluster_for_children(
				out_clusters, dir_header_size, max_child, child_records, child_lens, child_count
			);
			{
				zend_string *p1 = raidkon_ufsr_wire_pack_u64le(ZSTR_LEN(parent_path));
				zend_string *p2 = raidkon_ufsr_wire_pack_u64le(0);

				smart_str_appendl(&dir_prefix_placeholder, ZSTR_VAL(p1), ZSTR_LEN(p1));
				smart_str_appendl(&dir_prefix_placeholder, ZSTR_VAL(parent_path), ZSTR_LEN(parent_path));
				smart_str_appendl(&dir_prefix_placeholder, ZSTR_VAL(p2), ZSTR_LEN(p2));
				zend_string_release(p1);
				zend_string_release(p2);
				smart_str_0(&dir_prefix_placeholder);
			}
			if (!raidkon_ufsr_buckets_plan_record_chunks(
				out_clusters, RAIDKON_UFSR_PAGE_TYPE_DIR, cluster_type,
				ZSTR_VAL(dir_prefix_placeholder.s), ZSTR_LEN(dir_prefix_placeholder.s),
				child_records, child_count, child_lens, &chunks
			)) {
				goto pack_fail;
			}
			end_offset = raidkon_ufsr_buckets_packed_chain_children_end_offset(
				out_clusters, RAIDKON_UFSR_PAGE_TYPE_DIR, cluster_type, cursor,
				(int) ZSTR_LEN(dir_prefix_placeholder.s), &chunks
			);
			raidkon_ufsr_blob_chunks_free(&chunks);
			{
				zend_string *p1 = raidkon_ufsr_wire_pack_u64le(ZSTR_LEN(parent_path));
				zend_string *p2 = raidkon_ufsr_wire_pack_u64le(end_offset);

				smart_str_appendl(&dir_prefix, ZSTR_VAL(p1), ZSTR_LEN(p1));
				smart_str_appendl(&dir_prefix, ZSTR_VAL(parent_path), ZSTR_LEN(parent_path));
				smart_str_appendl(&dir_prefix, ZSTR_VAL(p2), ZSTR_LEN(p2));
				zend_string_release(p1);
				zend_string_release(p2);
				smart_str_0(&dir_prefix);
			}
			if (!raidkon_ufsr_buckets_write_record_chain_sequential(
				img, out_clusters, RAIDKON_UFSR_PAGE_TYPE_DIR, cluster_type, cursor,
				ZSTR_VAL(dir_prefix.s), ZSTR_LEN(dir_prefix.s),
				child_records, child_count, child_lens, &page_offsets[i], &page_end
			)) {
				smart_str_free(&dir_prefix_placeholder);
				smart_str_free(&dir_prefix);
				goto pack_fail;
			}
			page_offsets[i] = cursor;
			cursor = page_end;
			smart_str_free(&dir_prefix_placeholder);
			smart_str_free(&dir_prefix);
			for (j = 0; j < child_count; j++) {
				efree(child_records[j]);
			}
			if (child_records) {
				efree(child_records);
			}
			if (child_lens) {
				efree(child_lens);
			}
		} else {
			int cluster_type;
			int pages;
			int need_bytes;
			int page_size;
			uint64_t chain_start;
			int p;

			raidkon_ufsr_payload_plan_chain(out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, (int) node->size, &cluster_type, &pages, &need_bytes);
			page_size = raidkon_ufsr_clusters_page_size_bytes(out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, cluster_type);
			chain_start = cursor;
			for (p = 0; p < pages; p++) {
				uint64_t offset = cursor + (uint64_t) p * (uint64_t) page_size;
				uint64_t next = p + 1 < pages ? cursor + (uint64_t) (p + 1) * (uint64_t) page_size : 0;
				zend_string *page = p == 0
					? raidkon_ufsr_page_encode_first(RAIDKON_UFSR_PAGE_TYPE_FILE, cluster_type, out_clusters, next, "", 0)
					: raidkon_ufsr_page_encode_continuation(chain_start, out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, cluster_type, next, "", 0);

				if (!raidkon_ufsr_image_write(img, (int) offset, ZSTR_VAL(page), ZSTR_LEN(page))) {
					zend_string_release(page);
					goto pack_fail;
				}
				zend_string_release(page);
			}
			page_offsets[i] = chain_start;
			node->pages = pages;
			node->cluster_type = cluster_type;
			cursor += (uint64_t) pages * (uint64_t) page_size;
		}
	}

	raidkon_ufsr_image_sync(img);

	/* rewrite directory children with real offsets */
	for (i = 0; i < sorted_count; i++) {
		raidkon_ufsr_pack_node_t *node = raidkon_ufsr_pack_find(&list, sorted_paths[i]);

		if (!node || !node->dir) {
			continue;
		}
		{
			uint64_t page_offset = page_offsets[i];
			raidkon_ufsr_directory_header_t header;
			raidkon_ufsr_page_view_t first_page;
			char **child_records = NULL;
			int *child_lens = NULL;
			int child_count = 0;
			int records_cap = 4;
			smart_str dir_prefix = {0};
			raidkon_ufsr_blob_chunks_t chunks = {NULL, NULL, 0};
			zend_string **children = NULL;
			int children_count = 0;
			int children_cap = 4;
			int child_index = 0;
			uint64_t page_cursor;
			int chunk_index = 0;
			int j;

			if (!raidkon_ufsr_directory_read_header(img, out_clusters, page_offset, &header)) {
				goto pack_fail;
			}
			if (!raidkon_ufsr_page_read(img, out_clusters, page_offset, -1, -1, &first_page)) {
				raidkon_ufsr_directory_header_free(&header);
				goto pack_fail;
			}
			for (j = 0; j < list.count; j++) {
				if (!raidkon_ufsr_pack_is_direct_child(sorted_paths[i], list.nodes[j].path)) {
					continue;
				}
				if (children == NULL || children_count >= children_cap) {
					children_cap = children_cap < 4 ? 4 : children_cap * 2;
					children = erealloc(children, children_cap * sizeof(zend_string *));
				}
				children[children_count++] = list.nodes[j].path;
			}
			for (j = 0; j < children_count; j++) {
				raidkon_ufsr_pack_node_t *cn = raidkon_ufsr_pack_find(&list, children[j]);
				zend_string *name;
				int child_type;
				zend_string *encoded;

				if (!cn) {
					continue;
				}
				name = raidkon_ufsr_internal_path_basename(children[j]);
				child_type = cn->dir ? RAIDKON_UFSR_CHILD_TYPE_DIR : RAIDKON_UFSR_CHILD_TYPE_FILE;
				encoded = raidkon_ufsr_child_encode(
					out_clusters, child_type, cn->mode, cn->uid, cn->gid,
					name, cn->size, 0, 1, 0, (int) time(NULL)
				);

				if (child_records == NULL || child_count >= records_cap) {
					records_cap = records_cap < 4 ? 4 : records_cap * 2;
					child_records = erealloc(child_records, records_cap * sizeof(char *));
					child_lens = erealloc(child_lens, records_cap * sizeof(int));
				}
				child_records[child_count] = raidkon_ufsr_pack_dup_record(encoded, &child_lens[child_count]);
				child_count++;
				zend_string_release(encoded);
				zend_string_release(name);
			}
			{
				zend_string *p1 = raidkon_ufsr_wire_pack_u64le(ZSTR_LEN(header.parent_path));
				zend_string *p2 = raidkon_ufsr_wire_pack_u64le(header.end_offset);

				smart_str_appendl(&dir_prefix, ZSTR_VAL(p1), ZSTR_LEN(p1));
				smart_str_appendl(&dir_prefix, ZSTR_VAL(header.parent_path), ZSTR_LEN(header.parent_path));
				smart_str_appendl(&dir_prefix, ZSTR_VAL(p2), ZSTR_LEN(p2));
				zend_string_release(p1);
				zend_string_release(p2);
				smart_str_0(&dir_prefix);
			}
			if (!raidkon_ufsr_buckets_plan_record_chunks(
				out_clusters, RAIDKON_UFSR_PAGE_TYPE_DIR, first_page.cluster_type,
				ZSTR_VAL(dir_prefix.s), ZSTR_LEN(dir_prefix.s),
				child_records, child_count, child_lens, &chunks
			)) {
				raidkon_ufsr_directory_header_free(&header);
				smart_str_free(&dir_prefix);
				if (children) {
					efree(children);
				}
				goto pack_fail;
			}
			page_cursor = page_offset;
			while (page_cursor != 0 && child_index < children_count) {
				raidkon_ufsr_page_view_t page;
				int region_start;
				size_t chunk_len;
				int region_end;
				int offset;

				if (page_cursor == page_offset && chunk_index == 0) {
					page = first_page;
				} else if (!raidkon_ufsr_page_read(img, out_clusters, page_cursor, -1, -1, &page)) {
					raidkon_ufsr_directory_header_free(&header);
					raidkon_ufsr_blob_chunks_free(&chunks);
					smart_str_free(&dir_prefix);
					if (children) {
						efree(children);
					}
					goto pack_fail;
				}
				region_start = chunk_index == 0 ? header.children_start : page.content_offset;
				chunk_len = chunk_index < chunks.count ? chunks.lens[chunk_index] : 0;
				region_end = region_start + (int) chunk_len;
				offset = region_start;
				while (offset < region_end && child_index < children_count) {
					raidkon_ufsr_pack_node_t *cn = raidkon_ufsr_pack_find(&list, children[child_index]);
					raidkon_ufsr_child_record_t child;
					int pages = 1;
					int cluster_type = 0;
					zend_string *encoded;
					int child_path_idx = -1;
					size_t encoded_len;

					for (j = 0; j < sorted_count; j++) {
						if (zend_string_equals(sorted_paths[j], children[child_index])) {
							child_path_idx = j;
							break;
						}
					}
					if (!raidkon_ufsr_child_read(img, out_clusters, offset, &child)) {
						raidkon_ufsr_directory_header_free(&header);
						raidkon_ufsr_blob_chunks_free(&chunks);
						smart_str_free(&dir_prefix);
						if (children) {
							efree(children);
						}
						goto pack_fail;
					}
					if (!cn) {
						raidkon_ufsr_child_record_free(&child);
						raidkon_ufsr_directory_header_free(&header);
						raidkon_ufsr_blob_chunks_free(&chunks);
						smart_str_free(&dir_prefix);
						if (children) {
							efree(children);
						}
						goto pack_fail;
					}
					if (cn->dir) {
						int dir_header_size = 16 + (int) ZSTR_LEN(children[child_index]);

						cluster_type = raidkon_ufsr_clusters_pick_dir_cluster(
							out_clusters, dir_header_size,
							raidkon_ufsr_page_header_size(RAIDKON_UFSR_PAGE_TYPE_DIR, out_clusters, false)
						);
					} else {
						int p_cluster;
						int p_pages;
						int p_need;

						raidkon_ufsr_payload_plan_chain(out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, (int) cn->size, &p_cluster, &p_pages, &p_need);
						pages = p_pages;
						cluster_type = p_cluster;
					}
					encoded = raidkon_ufsr_child_encode(
						out_clusters, child.type, child.mode, child.uid, child.gid,
						child.name, cn->size, cluster_type, pages,
						child_path_idx >= 0 ? page_offsets[child_path_idx] : 0,
						(int) time(NULL)
					);
					encoded_len = ZSTR_LEN(encoded);
					if (offset + (int) encoded_len > region_end) {
						zend_string_release(encoded);
						raidkon_ufsr_child_record_free(&child);
						raidkon_ufsr_directory_header_free(&header);
						raidkon_ufsr_blob_chunks_free(&chunks);
						smart_str_free(&dir_prefix);
						if (children) {
							efree(children);
						}
						goto pack_fail;
					}
					if (!raidkon_ufsr_image_write(img, offset, ZSTR_VAL(encoded), encoded_len)) {
						zend_string_release(encoded);
						raidkon_ufsr_child_record_free(&child);
						raidkon_ufsr_directory_header_free(&header);
						raidkon_ufsr_blob_chunks_free(&chunks);
						smart_str_free(&dir_prefix);
						if (children) {
							efree(children);
						}
						goto pack_fail;
					}
					offset += (int) encoded_len;
					zend_string_release(encoded);
					raidkon_ufsr_child_record_free(&child);
					child_index++;
				}
				if (child_index >= children_count) {
					break;
				}
				if (page.next_offset == 0) {
					raidkon_ufsr_directory_header_free(&header);
					raidkon_ufsr_blob_chunks_free(&chunks);
					smart_str_free(&dir_prefix);
					if (children) {
						efree(children);
					}
					goto pack_fail;
				}
				page_cursor = page.next_offset;
				chunk_index++;
			}
			if (child_index < children_count) {
				raidkon_ufsr_directory_header_free(&header);
				raidkon_ufsr_blob_chunks_free(&chunks);
				smart_str_free(&dir_prefix);
				if (children) {
					efree(children);
				}
				goto pack_fail;
			}
			raidkon_ufsr_directory_header_free(&header);
			raidkon_ufsr_blob_chunks_free(&chunks);
			smart_str_free(&dir_prefix);
			for (j = 0; j < child_count; j++) {
				efree(child_records[j]);
			}
			if (child_records) {
				efree(child_records);
			}
			if (child_lens) {
				efree(child_lens);
			}
			if (children) {
				efree(children);
			}
		}
	}
	raidkon_ufsr_image_sync(img);

	/* index */
	{
		int index_path_count = 0;
		zend_string **index_paths = ecalloc(sorted_count, sizeof(zend_string *));
		raidkon_ufsr_bucket_entry_t *buckets;
		uint64_t index_page_offset;
		int cluster_type;
		int index_page_size;
		int index_pages;
		uint64_t record_cursor;
		uint64_t *record_offsets;
		uint64_t min_hash;
		uint64_t max_hash;
		smart_str index_header = {0};
		smart_str bucket_blob = {0};
		int b;
		int j;

		for (i = 0; i < sorted_count; i++) {
			if (ZSTR_LEN(sorted_paths[i]) > 0) {
				index_paths[index_path_count++] = sorted_paths[i];
			}
		}
		buckets = ecalloc(index_path_count, sizeof(raidkon_ufsr_bucket_entry_t));
		for (b = 0; b < index_path_count; b++) {
			buckets[b].hash = raidkon_ufsr_path_hash(index_paths[b], path_hash_seed);
			buckets[b].record_offset = 0;
		}
		for (b = 0; b < index_path_count - 1; b++) {
			int j;

			for (j = b + 1; j < index_path_count; j++) {
				if (buckets[b].hash > buckets[j].hash) {
					raidkon_ufsr_bucket_entry_t tmp = buckets[b];

					buckets[b] = buckets[j];
					buckets[j] = tmp;
				}
			}
		}
		index_page_offset = cursor;
		cluster_type = raidkon_ufsr_clusters_pick_file_cluster(
			out_clusters,
			RAIDKON_UFSR_INDEX_HEADER_SIZE + index_path_count * RAIDKON_UFSR_BUCKET_SIZE,
			raidkon_ufsr_page_header_size(RAIDKON_UFSR_PAGE_TYPE_FILE, out_clusters, false)
		);
		index_page_size = raidkon_ufsr_clusters_page_size_bytes(out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, cluster_type);
		index_pages = raidkon_ufsr_buckets_sequential_page_count(
			out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, cluster_type,
			RAIDKON_UFSR_INDEX_HEADER_SIZE, index_path_count * RAIDKON_UFSR_BUCKET_SIZE
		);
		record_cursor = index_page_offset + (uint64_t) index_pages * (uint64_t) index_page_size;
		record_offsets = ecalloc(index_path_count, sizeof(uint64_t));
		for (b = 0; b < index_path_count; b++) {
			record_offsets[b] = record_cursor;
			record_cursor += (uint64_t) (40 + ZSTR_LEN(index_paths[b]));
		}
		min_hash = index_path_count > 0 ? buckets[0].hash : 0;
		max_hash = index_path_count > 0 ? buckets[index_path_count - 1].hash : 0;
		{
			zend_string *parts[6];

			parts[0] = raidkon_ufsr_wire_pack_u8(RAIDKON_UFSR_TYPE_INDEX_SORTED_HASH);
			parts[1] = raidkon_ufsr_wire_pack_u8(0);
			parts[2] = raidkon_ufsr_wire_pack_u8(0);
			parts[3] = raidkon_ufsr_wire_pack_u8(0);
			parts[4] = raidkon_ufsr_wire_pack_u64le(path_hash_seed);
			parts[5] = raidkon_ufsr_wire_pack_u64le((uint64_t) index_path_count);
			smart_str_appendl(&index_header, ZSTR_VAL(parts[0]), ZSTR_LEN(parts[0]));
			smart_str_appendl(&index_header, ZSTR_VAL(parts[1]), ZSTR_LEN(parts[1]));
			smart_str_appendl(&index_header, ZSTR_VAL(parts[2]), ZSTR_LEN(parts[2]));
			smart_str_appendl(&index_header, ZSTR_VAL(parts[3]), ZSTR_LEN(parts[3]));
			smart_str_appendl(&index_header, ZSTR_VAL(parts[4]), ZSTR_LEN(parts[4]));
			smart_str_appendl(&index_header, ZSTR_VAL(parts[5]), ZSTR_LEN(parts[5]));
			zend_string_release(parts[0]);
			zend_string_release(parts[1]);
			zend_string_release(parts[2]);
			zend_string_release(parts[3]);
			zend_string_release(parts[4]);
			zend_string_release(parts[5]);
			{
				zend_string *min_p = raidkon_ufsr_wire_pack_u64le(min_hash);
				zend_string *max_p = raidkon_ufsr_wire_pack_u64le(max_hash);

				smart_str_appendl(&index_header, ZSTR_VAL(min_p), ZSTR_LEN(min_p));
				smart_str_appendl(&index_header, ZSTR_VAL(max_p), ZSTR_LEN(max_p));
				zend_string_release(min_p);
				zend_string_release(max_p);
			}
			smart_str_0(&index_header);
		}
		for (b = 0; b < index_path_count; b++) {
			zend_string *h = raidkon_ufsr_wire_pack_u64le(buckets[b].hash);
			zend_string *r = raidkon_ufsr_wire_pack_u64le(record_offsets[b]);

			smart_str_appendl(&bucket_blob, ZSTR_VAL(h), ZSTR_LEN(h));
			smart_str_appendl(&bucket_blob, ZSTR_VAL(r), ZSTR_LEN(r));
			zend_string_release(h);
			zend_string_release(r);
			buckets[b].record_offset = record_offsets[b];
		}
		// smart_str_0 разыменовывает buf->s: при пустом индексе
		// (index_path_count == 0) ни index_header, ни bucket_blob не
		// заполнялись, и вызов падал с SIGSEGV (addr=0x10) — это
		// initRegistryFiles на пустом дереве.
		if (bucket_blob.s) {
			smart_str_0(&bucket_blob);
		} else {
			smart_str_appendl(&bucket_blob, "", 0);
			smart_str_0(&bucket_blob);
		}
		if (!index_header.s) {
			smart_str_appendl(&index_header, "", 0);
			smart_str_0(&index_header);
		}
		if (!raidkon_ufsr_buckets_write_chain_sequential(
			img, out_clusters, RAIDKON_UFSR_PAGE_TYPE_FILE, cluster_type,
			index_page_offset, ZSTR_VAL(index_header.s), ZSTR_LEN(index_header.s),
			ZSTR_VAL(bucket_blob.s), ZSTR_LEN(bucket_blob.s), NULL, NULL
		)) {
			smart_str_free(&index_header);
			smart_str_free(&bucket_blob);
			efree(buckets);
			efree(record_offsets);
			efree(index_paths);
			goto pack_fail;
		}
		for (b = 0; b < index_path_count; b++) {
			zend_string *path = index_paths[b];
			zend_string *parent = raidkon_ufsr_internal_path_dirname(path);
			uint64_t parent_offset;
			zend_string *basename;
			raidkon_ufsr_child_record_t child;
			int parent_idx = -1;

			for (j = 0; j < sorted_count; j++) {
				if (zend_string_equals(sorted_paths[j], parent)) {
					parent_idx = j;
					break;
				}
			}
			parent_offset = parent_idx >= 0 ? page_offsets[parent_idx] : 0;
			basename = raidkon_ufsr_internal_path_basename(path);
			if (!raidkon_ufsr_directory_find_child(img, out_clusters, parent_offset, basename, &child)) {
				zend_string_release(parent);
				zend_string_release(basename);
				continue;
			}
			{
				smart_str rec = {0};
				uint64_t path_idx = 0;

				for (j = 0; j < sorted_count; j++) {
					if (zend_string_equals(sorted_paths[j], path)) {
						path_idx = page_offsets[j];
						break;
					}
				}
				{
					zend_string *parts[6];

					parts[0] = raidkon_ufsr_wire_pack_u64le(raidkon_ufsr_path_hash(path, path_hash_seed));
					parts[1] = raidkon_ufsr_wire_pack_u64le(ZSTR_LEN(path));
					parts[2] = raidkon_ufsr_wire_pack_u64le(parent_offset);
					parts[3] = raidkon_ufsr_wire_pack_u64le((uint64_t) child.offset - (int) parent_offset);
					parts[4] = raidkon_ufsr_wire_pack_u64le(path_idx);
					smart_str_appendl(&rec, ZSTR_VAL(parts[0]), ZSTR_LEN(parts[0]));
					smart_str_appendl(&rec, ZSTR_VAL(parts[1]), ZSTR_LEN(parts[1]));
					smart_str_appendl(&rec, ZSTR_VAL(path), ZSTR_LEN(path));
					smart_str_appendl(&rec, ZSTR_VAL(parts[2]), ZSTR_LEN(parts[2]));
					smart_str_appendl(&rec, ZSTR_VAL(parts[3]), ZSTR_LEN(parts[3]));
					smart_str_appendl(&rec, ZSTR_VAL(parts[4]), ZSTR_LEN(parts[4]));
					zend_string_release(parts[0]);
					zend_string_release(parts[1]);
					zend_string_release(parts[2]);
					zend_string_release(parts[3]);
					zend_string_release(parts[4]);
					smart_str_0(&rec);
				}
				raidkon_ufsr_image_write(img, (int64_t) record_offsets[b], ZSTR_VAL(rec.s), ZSTR_LEN(rec.s));
				smart_str_free(&rec);
			}
			raidkon_ufsr_child_record_free(&child);
			zend_string_release(parent);
			zend_string_release(basename);
		}
		cursor = record_cursor;
		smart_str_free(&index_header);
		smart_str_free(&bucket_blob);
		efree(buckets);
		efree(record_offsets);
		efree(index_paths);
		out_superblock->index_page_offset = index_page_offset;
	}

	raidkon_ufsr_pack_init_free_list_slots(img, out_clusters, free_dirs, free_files);
	if (!raidkon_ufsr_image_write(img, RAIDKON_UFSR_CLUSTERS_OFFSET, ZSTR_VAL(clusters_raw), ZSTR_LEN(clusters_raw))) {
		goto pack_fail;
	}
	out_superblock->root_page_offset = page_offsets[0];
	out_superblock->clusters_length = clusters_len;
	out_superblock->free_dirs_cluster_offset = free_dirs;
	out_superblock->free_files_cluster_offset = free_files;
	out_superblock->size = cursor;
	if (!raidkon_ufsr_superblock_write(img, out_superblock)) {
		goto pack_fail;
	}
	if (!raidkon_ufsr_image_truncate(img, (int64_t) cursor)) {
		goto pack_fail;
	}
	raidkon_ufsr_image_sync(img);
	zend_string_release(clusters_raw);
	efree(sorted_paths);
	efree(page_offsets);
	raidkon_ufsr_pack_nodes_free(&list);

	return 1;

pack_fail:
	zend_string_release(clusters_raw);
	if (sorted_paths) {
		efree(sorted_paths);
	}
	if (page_offsets) {
		efree(page_offsets);
	}
	raidkon_ufsr_pack_nodes_free(&list);

	return 0;
}
