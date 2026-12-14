#ifndef RAIDKON_UFSR_INTERNAL_H
#define RAIDKON_UFSR_INTERNAL_H

#include "php.h"
#include "../../raidkon_php_compat.h"
#include "../../raidkon_arginfo.h"
#include <stdint.h>
#include <stdbool.h>

#define RAIDKON_UFSR_NS "raidkon\\unified\\fs\\provider\\ufsr\\"

#define RAIDKON_UFSR_MAGIC "UFSR"
#define RAIDKON_UFSR_FORMAT_VERSION 1
#define RAIDKON_UFSR_SUPERBLOCK_SIZE 56
#define RAIDKON_UFSR_CLUSTERS_OFFSET 56
#define RAIDKON_UFSR_FREE_LIST_REGION_SIZE 8388608
#define RAIDKON_UFSR_PACK_MOUNT "/container/app"
#define RAIDKON_UFSR_DEFAULT_CLUSTERS "8.16;2.4"

#define RAIDKON_UFSR_PAGE_TYPE_DIR 0
#define RAIDKON_UFSR_PAGE_TYPE_FILE 1
#define RAIDKON_UFSR_PAGE_TYPE_SYMLINK 2

#define RAIDKON_UFSR_CHILD_TYPE_DIR 0
#define RAIDKON_UFSR_CHILD_TYPE_FILE 1
#define RAIDKON_UFSR_CHILD_TYPE_SYMLINK 2

#define RAIDKON_UFSR_TYPE_INDEX_SORTED_HASH 0
#define RAIDKON_UFSR_BUCKET_SIZE 16
#define RAIDKON_UFSR_FREE_RANGE_SIZE 16
#define RAIDKON_UFSR_INDEX_HEADER_SIZE 36
#define RAIDKON_UFSR_CHILD_FIXED_SIZE 47

typedef struct {
	uint64_t root_page_offset;
	uint64_t index_page_offset;
	uint64_t clusters_length;
	uint64_t free_dirs_cluster_offset;
	uint64_t free_files_cluster_offset;
	uint64_t size;
} raidkon_ufsr_superblock_t;

typedef struct {
	int *dir_sizes_kib;
	int dir_count;
	int *file_sizes_kib;
	int file_count;
	int dun_bits;
	int fun_bits;
} raidkon_ufsr_clusters_t;

typedef struct {
	uint64_t page_offset;
	int page_type;
	int cluster_type;
	int64_t page_size_bytes;
	int64_t content_offset;
	int64_t content_size;
	uint64_t next_offset;
	bool is_continuation;
	uint64_t chain_start_offset;
} raidkon_ufsr_page_view_t;

typedef struct {
	int64_t offset;
	int type;
	bool deleted;
	uint32_t create_at;
	uint32_t last_update_at;
	uint32_t atime;
	uint32_t ctime;
	uint32_t mode;
	uint16_t uid;
	uint16_t gid;
	zend_string *name;
	uint64_t size;
	int cluster_type;
	uint16_t pages;
	uint64_t content_offset;
} raidkon_ufsr_child_record_t;

typedef struct {
	zend_string *parent_path;
	uint64_t end_offset;
	int64_t children_start;
} raidkon_ufsr_directory_header_t;

typedef struct {
	int type_index;
	uint64_t path_hash_seed;
	uint64_t bucket_count;
	uint64_t min_hash;
	uint64_t max_hash;
	int64_t bucket_table_offset;
} raidkon_ufsr_index_header_t;

typedef struct {
	int64_t offset;
	uint64_t hash;
	zend_string *path;
	uint64_t parent_offset;
	uint64_t inner_parent_offset;
	uint64_t content_offset;
} raidkon_ufsr_index_record_t;

typedef struct {
	zend_string *internal_path;
	int type;
	uint32_t mode;
	uint16_t uid;
	uint16_t gid;
	uint32_t atime;
	uint32_t mtime;
	uint32_t ctime;
	uint64_t size;
	uint64_t content_offset;
	uint64_t parent_page_offset;
	int64_t child_offset;
	zend_string *symlink_target;
} raidkon_ufsr_resolved_entry_t;

typedef struct {
	uint64_t start;
	uint64_t end;
} raidkon_ufsr_free_range_t;

typedef struct {
	char **chunks;
	size_t *lens;
	int count;
} raidkon_ufsr_blob_chunks_t;

typedef struct {
	uint64_t hash;
	uint64_t record_offset;
} raidkon_ufsr_bucket_entry_t;

typedef struct {
	int cluster_type;
	int page_type;
	int pages;
	int64_t total_bytes;
	int64_t *page_offsets;
	int page_offset_count;
} raidkon_ufsr_payload_plan_t;

typedef struct {
	int fd;
	zend_string *path;
	bool writable;
	zend_object std;
} raidkon_ufsr_image_object;

typedef struct {
	raidkon_ufsr_image_object *image;
	raidkon_ufsr_superblock_t superblock;
	raidkon_ufsr_clusters_t clusters;
	zend_object std;
} raidkon_ufsr_image_mutator_object;

typedef struct {
	bool active;
	HashTable staged;
	zend_object std;
} raidkon_ufsr_pack_session_object;

typedef struct {
	zval image;
	zend_string *mount_path;
	bool allow_write;
	raidkon_ufsr_superblock_t superblock;
	raidkon_ufsr_clusters_t clusters;
	bool index_trusted;
	bool pack_active;
	zval pack_session_zv;
	raidkon_ufsr_pack_session_object *pack_session;
	zend_object *pack_session_obj;
	zend_object std;
} raidkon_ufsr_fs_object;

typedef struct {
	int position;
	int size;
	zend_string *mode;
	zend_string *uri;
	zend_string *write_buffer;
	zend_string *backing_cache;
	bool closed;
	bool native_io;
	bool append_mode;    /* режим 'a': писать через persist_append */
	zval owner_fs;
	zend_string *owner_path;
	uint64_t native_content_offset;
	int64_t native_logical_size;
	zval read_range;
	zval persist;
	zval persist_append;
	int read_timeout_seconds;
	int read_timeout_microseconds;
	int chunk_size;
	int read_buffer;
	int write_buffer_size;
	zend_object std;
} raidkon_ufsr_content_stream_object;

extern zend_class_entry *raidkon_ufsr_image_ce;
extern zend_class_entry *raidkon_ufsr_fs_ce;
extern zend_class_entry *raidkon_ufsr_superblock_ce;
extern zend_class_entry *raidkon_ufsr_clusters_ce;
extern zend_class_entry *raidkon_ufsr_content_stream_ce;
extern zend_class_entry *raidkon_ufsr_image_mutator_ce;

/* wire */
uint8_t raidkon_ufsr_wire_u8(const char *bytes, size_t len, int64_t offset);
uint16_t raidkon_ufsr_wire_u16le(const char *bytes, size_t len, int64_t offset);
uint32_t raidkon_ufsr_wire_u32le(const char *bytes, size_t len, int64_t offset);
uint64_t raidkon_ufsr_wire_u64le(const char *bytes, size_t len, int64_t offset);
zend_string *raidkon_ufsr_wire_pack_u8(int value);
zend_string *raidkon_ufsr_wire_pack_u16le(int value);
zend_string *raidkon_ufsr_wire_pack_u32le(int value);
zend_string *raidkon_ufsr_wire_pack_u64le(uint64_t value);
zend_string *raidkon_ufsr_wire_pack_u(int bits, int value);
int raidkon_ufsr_wire_u_le(const char *bytes, size_t len, int offset, int bits);

/* image */
raidkon_ufsr_image_object *raidkon_ufsr_image_from_zval(zval *zv);
zend_string *raidkon_ufsr_image_read(raidkon_ufsr_image_object *img, int64_t offset, int64_t length);
bool raidkon_ufsr_image_write(raidkon_ufsr_image_object *img, int64_t offset, const char *bytes, size_t len);
bool raidkon_ufsr_image_write_persistent(raidkon_ufsr_image_object *img, int64_t offset, const char *bytes, size_t len);
int64_t raidkon_ufsr_image_size(raidkon_ufsr_image_object *img);
int64_t raidkon_ufsr_image_refresh_size(raidkon_ufsr_image_object *img);
bool raidkon_ufsr_image_truncate(raidkon_ufsr_image_object *img, int64_t size);
void raidkon_ufsr_image_sync(raidkon_ufsr_image_object *img);
bool raidkon_ufsr_image_flock(raidkon_ufsr_image_object *img, int operation);
php_stream *raidkon_ufsr_open_host_file(const char *path, const char *mode);
void raidkon_ufsr_image_close(raidkon_ufsr_image_object *img);
bool raidkon_ufsr_image_ensure_open(raidkon_ufsr_image_object *img);

/* superblock / clusters */
bool raidkon_ufsr_superblock_read(raidkon_ufsr_image_object *img, raidkon_ufsr_superblock_t *out);
bool raidkon_ufsr_superblock_write(raidkon_ufsr_image_object *img, const raidkon_ufsr_superblock_t *sb);
uint64_t raidkon_ufsr_superblock_data_region_start(const raidkon_ufsr_superblock_t *sb);
bool raidkon_ufsr_clusters_from_string(const char *raw, size_t raw_len, raidkon_ufsr_clusters_t *out);
bool raidkon_ufsr_clusters_from_image(raidkon_ufsr_image_object *img, const raidkon_ufsr_superblock_t *sb, raidkon_ufsr_clusters_t *out);
zend_string *raidkon_ufsr_clusters_serialize(const raidkon_ufsr_clusters_t *clusters);
void raidkon_ufsr_clusters_free(raidkon_ufsr_clusters_t *clusters);
int raidkon_ufsr_clusters_dir_type_bytes(const raidkon_ufsr_clusters_t *c);
int raidkon_ufsr_clusters_file_type_bytes(const raidkon_ufsr_clusters_t *c);
int raidkon_ufsr_clusters_page_size_bytes(const raidkon_ufsr_clusters_t *c, int page_type, int cluster_type);
int raidkon_ufsr_clusters_pick_dir_cluster(const raidkon_ufsr_clusters_t *c, int need_content_bytes, int header_bytes);
int raidkon_ufsr_clusters_pick_file_cluster(const raidkon_ufsr_clusters_t *c, int payload_bytes, int header_bytes);

/* internal path */
zend_string *raidkon_ufsr_internal_path_norm(zend_string *path);
zend_string *raidkon_ufsr_internal_path_to_internal(zend_string *mount_path, zend_string *canonical_path);
zend_string *raidkon_ufsr_internal_path_from_internal(zend_string *mount_path, zend_string *internal);
zend_string *raidkon_ufsr_internal_path_dirname(zend_string *internal);
zend_string *raidkon_ufsr_internal_path_basename(zend_string *internal);
zend_string *raidkon_ufsr_internal_path_join(zend_string *parent, zend_string *name);
int raidkon_ufsr_internal_path_depth(zend_string *internal);
/* fromPath/segments: объявлены в bindings, определены в ufsr_format.c */
zend_string *raidkon_ufsr_internal_path_from_path(zend_string *mount_path, zend_string *path);
void raidkon_ufsr_internal_path_segments(zend_string *path, zval *return_value);

/* path hasher */
uint64_t raidkon_ufsr_path_hash(zend_string *internal_path, uint64_t seed);

/* page layout */
bool raidkon_ufsr_page_read(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t page_offset,
	int chain_page_type,
	int chain_cluster_type,
	raidkon_ufsr_page_view_t *out
);
int raidkon_ufsr_page_header_size(int page_type, const raidkon_ufsr_clusters_t *clusters, bool continuation);
zend_string *raidkon_ufsr_page_encode_first(
	int page_type, int cluster_type, const raidkon_ufsr_clusters_t *clusters,
	uint64_t next_offset, const char *content, size_t content_len
);
zend_string *raidkon_ufsr_page_encode_continuation(
	uint64_t chain_start, const raidkon_ufsr_clusters_t *clusters,
	int page_type, int cluster_type, uint64_t next_offset, const char *content, size_t content_len
);

/* child record */
void raidkon_ufsr_child_record_free(raidkon_ufsr_child_record_t *child);
bool raidkon_ufsr_child_read(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	int offset, raidkon_ufsr_child_record_t *out
);
int raidkon_ufsr_child_size_bytes(const raidkon_ufsr_clusters_t *clusters, int type, zend_string *name);
zend_string *raidkon_ufsr_child_encode(
	const raidkon_ufsr_clusters_t *clusters, int type, int mode, int uid, int gid,
	zend_string *name, uint64_t size, int cluster_type, int pages, uint64_t content_offset, int now
);
zend_string *raidkon_ufsr_child_encode_state(
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_child_record_t *child,
	uint64_t size,
	int cluster_type,
	int pages,
	uint64_t content_offset
);

/* directory */
bool raidkon_ufsr_directory_read_header(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset, raidkon_ufsr_directory_header_t *out
);
void raidkon_ufsr_directory_header_free(raidkon_ufsr_directory_header_t *hdr);
bool raidkon_ufsr_directory_find_child(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset, zend_string *name, raidkon_ufsr_child_record_t *out
);
typedef void (*raidkon_ufsr_child_consumer_fn)(raidkon_ufsr_child_record_t *child, void *ctx);
void raidkon_ufsr_directory_each_child(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset, raidkon_ufsr_child_consumer_fn consumer, void *ctx
);

void raidkon_ufsr_directory_list_active_child_names(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t dir_page_offset,
	zval *return_value
);

/* payload */
zend_string *raidkon_ufsr_payload_read(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t content_offset, int logical_size
);
zend_string *raidkon_ufsr_payload_read_range(
	raidkon_ufsr_image_object *img, const raidkon_ufsr_clusters_t *clusters,
	uint64_t content_offset, int logical_size, int offset, int length
);

/* path resolver */
void raidkon_ufsr_resolved_entry_free(raidkon_ufsr_resolved_entry_t *entry);
bool raidkon_ufsr_path_resolve(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	bool *index_trusted,
	bool allow_write,
	raidkon_ufsr_resolved_entry_t *out
);

/* buckets / chains */
void raidkon_ufsr_blob_chunks_free(raidkon_ufsr_blob_chunks_t *c);
int raidkon_ufsr_buckets_sequential_page_count(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	int first_page_prefix_len,
	int blob_len
);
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
);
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
);
uint64_t raidkon_ufsr_buckets_packed_chain_children_end_offset(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int cluster_type,
	uint64_t page_offset,
	int first_page_prefix_len,
	raidkon_ufsr_blob_chunks_t *record_chunks
);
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
);
bool raidkon_ufsr_buckets_read_all(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	int count,
	raidkon_ufsr_bucket_entry_t *out
);
bool raidkon_ufsr_buckets_write_all(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t index_page_offset,
	raidkon_ufsr_bucket_entry_t *buckets,
	int bucket_count
);

/* freelist */
bool raidkon_ufsr_freelist_read(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_cluster_offset,
	raidkon_ufsr_free_range_t **out_ranges,
	int *out_count
);
bool raidkon_ufsr_freelist_write(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t free_cluster_offset,
	raidkon_ufsr_free_range_t *ranges,
	int count
);
uint64_t raidkon_ufsr_freelist_total_free_bytes(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_superblock_t *superblock
);
bool raidkon_ufsr_freelist_append_range(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	uint64_t start,
	uint64_t end
);
bool raidkon_ufsr_freelist_grow_image(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	int need_bytes
);
uint64_t raidkon_ufsr_freelist_allocate(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const char *type,
	int need_bytes
);
void raidkon_ufsr_freelist_release_chain(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t content_offset,
	int pages,
	int page_type,
	int cluster_type
);
void raidkon_ufsr_sidecar_cleanup_locks(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock
);
bool raidkon_ufsr_directory_acquire_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset);
void raidkon_ufsr_directory_release_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset);

/* sidecar locks (SidecarLocks PHP-биндинги) */
zend_string *raidkon_ufsr_sidecar_base_path(raidkon_ufsr_image_object *img);
zend_string *raidkon_ufsr_sidecar_dirent_lock_path(raidkon_ufsr_image_object *img, uint64_t parent_offset);
zend_string *raidkon_ufsr_sidecar_freelist_lock_path(raidkon_ufsr_image_object *img, const char *lock_type, uint64_t range_start);
bool raidkon_ufsr_sidecar_reserved_prefixes(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	raidkon_ufsr_free_range_t **out,
	int *out_count
);
bool raidkon_ufsr_sidecar_overlaps_reserved(uint64_t start, uint64_t length, raidkon_ufsr_free_range_t *reserved, int reserved_count);
bool raidkon_ufsr_sidecar_acquire_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset, int attempts);
void raidkon_ufsr_sidecar_release_dirent_lock(raidkon_ufsr_image_object *img, uint64_t parent_offset);
bool raidkon_ufsr_sidecar_acquire_freelist_lock(
	raidkon_ufsr_image_object *img,
	const char *lock_type,
	uint64_t range_start,
	uint64_t reserved_bytes,
	int attempts
);
void raidkon_ufsr_sidecar_release_freelist_lock(raidkon_ufsr_image_object *img, const char *lock_type, uint64_t range_start);

/* index / directory / payload writers */
uint64_t raidkon_ufsr_directory_end_offset_field_abs(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset
);
uint64_t raidkon_ufsr_directory_children_physical_end(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t parent_page_offset
);
bool raidkon_ufsr_payload_can_write_in_place(
	const raidkon_ufsr_resolved_entry_t *entry,
	const raidkon_ufsr_clusters_t *clusters,
	int new_size
);
bool raidkon_ufsr_payload_write_in_place(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_resolved_entry_t *entry,
	const char *data,
	size_t data_len
);
bool raidkon_ufsr_index_read_header(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	raidkon_ufsr_index_header_t *out
);
bool raidkon_ufsr_index_find_record_offset(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	uint64_t hash,
	uint64_t *out_record_offset
);
bool raidkon_ufsr_index_read_record(
	raidkon_ufsr_image_object *img,
	uint64_t record_offset,
	raidkon_ufsr_index_record_t *out
);
void raidkon_ufsr_index_record_free(raidkon_ufsr_index_record_t *rec);
int raidkon_ufsr_buckets_data_byte_offset(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	int data_byte_offset
);
bool raidkon_ufsr_buckets_read_at(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	uint64_t index_page_offset,
	int bucket_index,
	raidkon_ufsr_bucket_entry_t *out
);
bool raidkon_ufsr_directory_ensure_children_capacity(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t parent_page_offset,
	uint64_t required_end_offset
);
uint64_t raidkon_ufsr_directory_reserve_child(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t parent_page_offset,
	int child_size
);
bool raidkon_ufsr_directory_write_bytes(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	uint64_t parent_page_offset,
	uint64_t absolute_offset,
	const char *bytes,
	size_t bytes_len
);
uint64_t raidkon_ufsr_directory_parent_page_for_internal(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path
);
void raidkon_ufsr_payload_plan_chain(
	const raidkon_ufsr_clusters_t *clusters,
	int page_type,
	int data_length,
	int *cluster_type,
	int *pages,
	int *need_bytes
);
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
);
bool raidkon_ufsr_payload_rewrite_existing(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	const raidkon_ufsr_resolved_entry_t *entry,
	const char *data,
	size_t data_len,
	raidkon_ufsr_payload_plan_t *out
);
void raidkon_ufsr_payload_plan_free(raidkon_ufsr_payload_plan_t *plan);
bool raidkon_ufsr_child_patch_payload_meta(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	int child_offset,
	uint64_t size,
	int cluster_type,
	int pages,
	uint64_t content_offset
);
bool raidkon_ufsr_child_patch_deleted(raidkon_ufsr_image_object *img, int offset, bool deleted);
bool raidkon_ufsr_child_patch_times(
	raidkon_ufsr_image_object *img, int offset, int mtime, int atime, int ctime
);
bool raidkon_ufsr_child_patch_mode_owner(
	raidkon_ufsr_image_object *img, int offset, int mode, int uid, int gid
);
uint64_t raidkon_ufsr_index_allocate_record(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	zend_string *path
);
bool raidkon_ufsr_index_write_record(
	raidkon_ufsr_image_object *img,
	uint64_t record_offset,
	zend_string *path,
	uint64_t seed,
	uint64_t parent_offset,
	uint64_t inner_parent_offset,
	uint64_t content_offset
);
bool raidkon_ufsr_index_insert(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	zend_string *path,
	uint64_t parent_offset,
	uint64_t child_offset,
	uint64_t content_offset
);
bool raidkon_ufsr_index_remove(
	raidkon_ufsr_image_object *img,
	const raidkon_ufsr_clusters_t *clusters,
	raidkon_ufsr_superblock_t *superblock,
	zend_string *path
);

/* packer */
bool raidkon_ufsr_image_packer_pack(
	raidkon_ufsr_image_object *img,
	zval *registry_zv,
	raidkon_ufsr_superblock_t *out_superblock,
	raidkon_ufsr_clusters_t *out_clusters
);

/* zend class registration */
void raidkon_ufsr_register_mutator_class(void);
void raidkon_ufsr_register_content_stream_class(void);
void raidkon_ufsr_register_entity_info_class(void);
void raidkon_ufsr_register_writer_classes(void);
void raidkon_ufsr_register_bindings(void);
void raidkon_ufsr_register_freelist_bindings(void);

/* zend helpers */
zend_class_entry *raidkon_ufsr_lookup_class(const char *suffix);
void raidkon_ufsr_throw_runtime(const char *message);
bool raidkon_ufsr_zval_to_superblock(zval *zv, raidkon_ufsr_superblock_t *out);
bool raidkon_ufsr_zval_to_clusters(zval *zv, raidkon_ufsr_clusters_t *out);
zval *raidkon_ufsr_superblock_to_zval(const raidkon_ufsr_superblock_t *sb, zval *out);
zval *raidkon_ufsr_clusters_to_zval(const raidkon_ufsr_clusters_t *clusters, zval *out);

void raidkon_ufsr_register_format_classes(void);
void raidkon_ufsr_register_image_class(void);
void raidkon_ufsr_register_fs_class(void);
void raidkon_ufsr_attach_fs_interface(void);
void raidkon_ufsr_recover_all_after_embed_proc_epoch(void);
void raidkon_ufsr_recover_all_after_embed_proc_epoch_impl(void);
void raidkon_ufsr_fs_live_mshutdown(void);
void raidkon_ufsr_minit(void);
void raidkon_ufsr_mshutdown(void);
bool raidkon_ufsr_mutator_write_file_content(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	const raidkon_ufsr_resolved_entry_t *entry,
	const char *data,
	size_t data_len
);
bool raidkon_ufsr_mutator_delete_entry(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	const raidkon_ufsr_resolved_entry_t *entry
);
bool raidkon_ufsr_mutator_ensure_directory(
	raidkon_ufsr_image_object *img,
	raidkon_ufsr_superblock_t *sb,
	raidkon_ufsr_clusters_t *clusters,
	zend_string *internal_path,
	int mode,
	int uid,
	int gid,
	bool recursive
);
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
);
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
);

bool raidkon_ufsr_zval_to_resolved_entry(zval *zv, raidkon_ufsr_resolved_entry_t *out);

void raidkon_ufsr_late_minit(void);

int raidkon_ufsr_fs_put_content_internal(
	raidkon_ufsr_fs_object *fs, zend_string *internal, const char *data, size_t data_len
);
raidkon_ufsr_fs_object *raidkon_ufsr_fs_from_zobj(zend_object *obj);
zend_string *raidkon_ufsr_fs_to_internal(raidkon_ufsr_fs_object *fs, zend_string *path);
bool raidkon_ufsr_fs_resolve(
	raidkon_ufsr_fs_object *fs, zend_string *internal, raidkon_ufsr_resolved_entry_t *out
);
zval *raidkon_ufsr_entity_info_create_zval(
	zval *path_zv, zval *entry_zv, zend_string *symlink_target, bool writable, zval *out
);

#endif
