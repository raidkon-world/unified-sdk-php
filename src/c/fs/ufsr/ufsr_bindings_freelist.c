#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "ufsr_bindings_helpers.h"
#include "Zend/zend_exceptions.h"

zend_class_entry *raidkon_ufsr_free_range_ce;

static zend_long raidkon_ufsr_bindings_read_long(zval *obj, const char *prop)
{
	zval rv;
	zval *zv = zend_read_property(Z_OBJCE_P(obj), Z_OBJ_P(obj), prop, strlen(prop), 1, &rv);

	return zval_get_long(zv);
}

static zval *raidkon_ufsr_bindings_free_range_to_zval(uint64_t start, uint64_t end, zval *out)
{
	object_init_ex(out, raidkon_ufsr_free_range_ce);
	zend_update_property_long(raidkon_ufsr_free_range_ce, Z_OBJ_P(out), "start", sizeof("start") - 1, (zend_long) start);
	zend_update_property_long(raidkon_ufsr_free_range_ce, Z_OBJ_P(out), "end", sizeof("end") - 1, (zend_long) end);

	return out;
}

static bool raidkon_ufsr_bindings_free_range_from_zval(zval *zv, uint64_t *start, uint64_t *end)
{
	if (Z_TYPE_P(zv) != IS_OBJECT) {
		return 0;
	}
	*start = (uint64_t) raidkon_ufsr_bindings_read_long(zv, "start");
	*end = (uint64_t) raidkon_ufsr_bindings_read_long(zv, "end");

	return 1;
}

/* --- FreeRange --- */
ZEND_BEGIN_ARG_INFO_EX(arginfo_ufsr_free_range_construct, 0, 0, 2)
	ZEND_ARG_TYPE_INFO(0, start, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, end, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_range, __construct)
{
	zend_long start, end;
	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(start)
		Z_PARAM_LONG(end)
	ZEND_PARSE_PARAMETERS_END();
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "start", sizeof("start") - 1, start);
	zend_update_property_long(Z_OBJCE_P(ZEND_THIS), Z_OBJ_P(ZEND_THIS), "end", sizeof("end") - 1, end);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_free_range_length, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_range, length)
{
	zend_long start = raidkon_ufsr_bindings_read_long(ZEND_THIS, "start");
	zend_long end = raidkon_ufsr_bindings_read_long(ZEND_THIS, "end");

	RETURN_LONG(end - start);
}

static const zend_function_entry raidkon_ufsr_free_range_methods[] = {
	ZEND_ME(raidkon_ufsr_free_range, __construct, arginfo_ufsr_free_range_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_free_range, length, arginfo_ufsr_free_range_length, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- FreeRangeList --- */
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_freelist_read, 0, 3, IS_ARRAY, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_TYPE_INFO(0, freeClusterOffset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_range_list, read)
{
	zval *image_zv, *clusters_zv;
	zend_long free_cluster_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_free_range_t *ranges = NULL;
	int count = 0;
	int i;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_LONG(free_cluster_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_freelist_read(img, &clusters, (uint64_t) free_cluster_offset, &ranges, &count)) {
		RETURN_THROWS();
	}
	array_init(return_value);
	for (i = 0; i < count; i++) {
		zval range_zv;

		raidkon_ufsr_bindings_free_range_to_zval(ranges[i].start, ranges[i].end, &range_zv);
		add_next_index_zval(return_value, &range_zv);
	}
	if (ranges) {
		efree(ranges);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_freelist_write, 0, 4, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_TYPE_INFO(0, freeClusterOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, ranges, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_range_list, write)
{
	zval *image_zv, *clusters_zv, *ranges_zv;
	zend_long free_cluster_offset;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	raidkon_ufsr_free_range_t *ranges = NULL;
	int count = 0;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_LONG(free_cluster_offset)
		Z_PARAM_ARRAY(ranges_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	{
		zval *item;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(ranges_zv), item) {
			uint64_t start, end;

			if (!raidkon_ufsr_bindings_free_range_from_zval(item, &start, &end)) {
				if (ranges) {
					efree(ranges);
				}
				RETURN_THROWS();
			}
			ranges = erealloc(ranges, (count + 1) * sizeof(raidkon_ufsr_free_range_t));
			ranges[count].start = start;
			ranges[count].end = end;
			count++;
		} ZEND_HASH_FOREACH_END();
	}
	if (!raidkon_ufsr_freelist_write(img, &clusters, (uint64_t) free_cluster_offset, ranges, count)) {
		if (ranges) {
			efree(ranges);
		}
		RETURN_THROWS();
	}
	if (ranges) {
		efree(ranges);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_freelist_append, 0, 5, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, range, raidkon\\unified\\fs\\provider\\ufsr\\FreeRange, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_range_list, append)
{
	zval *image_zv, *clusters_zv, *superblock_zv, *range_zv;
	zend_string *type;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	uint64_t start, end;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_ZVAL(superblock_zv)
		Z_PARAM_STR(type)
		Z_PARAM_OBJECT_OF_CLASS(range_zv, raidkon_ufsr_free_range_ce)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb) || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_bindings_free_range_from_zval(range_zv, &start, &end)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_freelist_append_range(img, &clusters, &sb, ZSTR_VAL(type), start, end)) {
		RETURN_THROWS();
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_freelist_total, 0, 3, IS_DOUBLE, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_range_list, totalFreeBytes)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_ZVAL(superblock_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_DOUBLE(0);
	}
	if (!raidkon_ufsr_bindings_superblock(superblock_zv, &sb) || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	RETURN_DOUBLE((double) raidkon_ufsr_freelist_total_free_bytes(img, &clusters, &sb));
}

static const zend_function_entry raidkon_ufsr_freelist_methods[] = {
	ZEND_ME(raidkon_ufsr_free_range_list, read, arginfo_ufsr_freelist_read, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_free_range_list, write, arginfo_ufsr_freelist_write, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_free_range_list, append, arginfo_ufsr_freelist_append, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_free_range_list, totalFreeBytes, arginfo_ufsr_freelist_total, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- SidecarLocks --- */
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_base_path, 0, 1, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, basePath)
{
	zval *image_zv;
	raidkon_ufsr_image_object *img;
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_EMPTY_STRING();
	}
	path = raidkon_ufsr_sidecar_base_path(img);
	RETURN_STR(path);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_dirent_lock_path, 0, 2, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, parentOffset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, direntLockPath)
{
	zval *image_zv;
	zend_long parent_offset;
	raidkon_ufsr_image_object *img;
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(parent_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_EMPTY_STRING();
	}
	path = raidkon_ufsr_sidecar_dirent_lock_path(img, (uint64_t) parent_offset);
	RETURN_STR(path);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_freelist_lock_path, 0, 3, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, rangeStart, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, freelistLockPath)
{
	zval *image_zv;
	zend_string *type;
	zend_long range_start;
	raidkon_ufsr_image_object *img;
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_STR(type)
		Z_PARAM_LONG(range_start)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_EMPTY_STRING();
	}
	path = raidkon_ufsr_sidecar_freelist_lock_path(img, ZSTR_VAL(type), (uint64_t) range_start);
	RETURN_STR(path);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_reserved_prefixes, 0, 2, IS_ARRAY, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, reservedPrefixes)
{
	zval *image_zv;
	zend_string *type;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_free_range_t *reserved = NULL;
	int count = 0;
	int i;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_STR(type)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		array_init(return_value);

		return;
	}
	raidkon_ufsr_sidecar_reserved_prefixes(img, ZSTR_VAL(type), &reserved, &count);
	array_init(return_value);
	for (i = 0; i < count; i++) {
		zval item;

		array_init(&item);
		add_assoc_long(&item, "start", (zend_long) reserved[i].start);
		add_assoc_long(&item, "end", (zend_long) reserved[i].end);
		add_next_index_zval(return_value, &item);
	}
	if (reserved) {
		efree(reserved);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_overlaps_reserved, 0, 3, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, start, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, length, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, reserved, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, overlapsReserved)
{
	zend_long start, length;
	zval *reserved_zv;
	raidkon_ufsr_free_range_t *reserved = NULL;
	int count = 0;
	bool overlaps;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_LONG(start)
		Z_PARAM_LONG(length)
		Z_PARAM_ARRAY(reserved_zv)
	ZEND_PARSE_PARAMETERS_END();
	{
		zval *item;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(reserved_zv), item) {
			zval *start_zv, *end_zv;

			if (Z_TYPE_P(item) != IS_ARRAY) {
				continue;
			}
			start_zv = zend_hash_str_find(Z_ARRVAL_P(item), "start", sizeof("start") - 1);
			end_zv = zend_hash_str_find(Z_ARRVAL_P(item), "end", sizeof("end") - 1);
			if (!start_zv || !end_zv) {
				continue;
			}
			reserved = erealloc(reserved, (count + 1) * sizeof(raidkon_ufsr_free_range_t));
			reserved[count].start = (uint64_t) zval_get_long(start_zv);
			reserved[count].end = (uint64_t) zval_get_long(end_zv);
			count++;
		} ZEND_HASH_FOREACH_END();
	}
	overlaps = raidkon_ufsr_sidecar_overlaps_reserved((uint64_t) start, (uint64_t) length, reserved, count);
	if (reserved) {
		efree(reserved);
	}
	RETURN_BOOL(overlaps);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_acquire_dirent_lock, 0, 2, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, parentOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, attempts, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, acquireDirentLock)
{
	zval *image_zv;
	zend_long parent_offset, attempts = 40;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(2, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(parent_offset)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(attempts)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_FALSE;
	}
	RETURN_BOOL(raidkon_ufsr_sidecar_acquire_dirent_lock(img, (uint64_t) parent_offset, (int) attempts));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_release_dirent_lock, 0, 2, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, parentOffset, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, releaseDirentLock)
{
	zval *image_zv;
	zend_long parent_offset;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_LONG(parent_offset)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		return;
	}
	raidkon_ufsr_sidecar_release_dirent_lock(img, (uint64_t) parent_offset);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_acquire_freelist_lock, 0, 4, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, rangeStart, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, reservedBytes, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, attempts, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, acquireFreelistLock)
{
	zval *image_zv;
	zend_string *type;
	zend_long range_start, reserved_bytes, attempts = 40;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(4, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_STR(type)
		Z_PARAM_LONG(range_start)
		Z_PARAM_LONG(reserved_bytes)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(attempts)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		RETURN_FALSE;
	}
	RETURN_BOOL(raidkon_ufsr_sidecar_acquire_freelist_lock(
		img, ZSTR_VAL(type), (uint64_t) range_start, (uint64_t) reserved_bytes, (int) attempts
	));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_release_freelist_lock, 0, 3, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, rangeStart, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, releaseFreelistLock)
{
	zval *image_zv;
	zend_string *type;
	zend_long range_start;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_STR(type)
		Z_PARAM_LONG(range_start)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img) {
		return;
	}
	raidkon_ufsr_sidecar_release_freelist_lock(img, ZSTR_VAL(type), (uint64_t) range_start);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_sidecar_cleanup_locks, 0, 3, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_sidecar_locks, cleanupLocks)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_ZVAL(superblock_zv)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb) || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_sidecar_cleanup_locks(img, &clusters, &sb);
}

static const zend_function_entry raidkon_ufsr_sidecar_locks_methods[] = {
	ZEND_ME(raidkon_ufsr_sidecar_locks, basePath, arginfo_ufsr_sidecar_base_path, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, direntLockPath, arginfo_ufsr_sidecar_dirent_lock_path, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, freelistLockPath, arginfo_ufsr_sidecar_freelist_lock_path, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, reservedPrefixes, arginfo_ufsr_sidecar_reserved_prefixes, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, overlapsReserved, arginfo_ufsr_sidecar_overlaps_reserved, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, acquireDirentLock, arginfo_ufsr_sidecar_acquire_dirent_lock, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, releaseDirentLock, arginfo_ufsr_sidecar_release_dirent_lock, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, acquireFreelistLock, arginfo_ufsr_sidecar_acquire_freelist_lock, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, releaseFreelistLock, arginfo_ufsr_sidecar_release_freelist_lock, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_sidecar_locks, cleanupLocks, arginfo_ufsr_sidecar_cleanup_locks, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- FreeListAllocator --- */
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_allocator_allocate, 0, 4, IS_LONG, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, needBytes, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_list_allocator, allocate)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_string *type;
	zend_long need_bytes;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;
	uint64_t offset;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_ZVAL(superblock_zv)
		Z_PARAM_STR(type)
		Z_PARAM_LONG(need_bytes)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb) || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	offset = raidkon_ufsr_freelist_allocate(img, &clusters, &sb, ZSTR_VAL(type), (int) need_bytes);
	if (offset == 0) {
		RETURN_THROWS();
	}
	RETURN_LONG((zend_long) offset);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_ufsr_allocator_grow_image, 0, 4, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_TYPE_INFO(0, type, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, needBytes, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_list_allocator, growImage)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_string *type;
	zend_long need_bytes;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(5, 5)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_ZVAL(superblock_zv)
		Z_PARAM_STR(type)
		Z_PARAM_LONG(need_bytes)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb) || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_freelist_grow_image(img, &clusters, &sb, ZSTR_VAL(type), (int) need_bytes)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_superblock_to_zval(&sb, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_allocator_page_chain_ranges, 0, 6, IS_ARRAY, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_TYPE_INFO(0, contentOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, pages, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, pageType, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, clusterType, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_list_allocator, pageChainRanges)
{
	zval *image_zv, *clusters_zv;
	zend_long content_offset, pages, page_type, cluster_type;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_clusters_t clusters;
	uint64_t cursor;
	int i;

	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_LONG(content_offset)
		Z_PARAM_LONG(pages)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	array_init(return_value);
	cursor = (uint64_t) content_offset;
	for (i = 0; i < (int) pages && cursor != 0; i++) {
		raidkon_ufsr_page_view_t page;
		zval range_zv;

		if (!raidkon_ufsr_page_read(img, &clusters, cursor, -1, -1, &page)) {
			break;
		}
		raidkon_ufsr_bindings_free_range_to_zval(cursor, cursor + (uint64_t) page.page_size_bytes, &range_zv);
		add_next_index_zval(return_value, &range_zv);
		cursor = page.next_offset;
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_ufsr_allocator_release_chain, 0, 6, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, image, raidkon\\unified\\fs\\provider\\ufsr\\Image, 0)
	ZEND_ARG_OBJ_INFO(0, clusters, raidkon\\unified\\fs\\provider\\ufsr\\ClustersBlock, 0)
	ZEND_ARG_OBJ_INFO(0, superblock, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
	ZEND_ARG_TYPE_INFO(0, contentOffset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, pages, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, pageType, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, clusterType, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_free_list_allocator, releaseChain)
{
	zval *image_zv, *clusters_zv, *superblock_zv;
	zend_long content_offset, pages, page_type, cluster_type;
	raidkon_ufsr_image_object *img;
	raidkon_ufsr_superblock_t sb;
	raidkon_ufsr_clusters_t clusters;

	ZEND_PARSE_PARAMETERS_START(7, 7)
		Z_PARAM_OBJECT_OF_CLASS(image_zv, raidkon_ufsr_image_ce)
		Z_PARAM_ZVAL(clusters_zv)
		Z_PARAM_ZVAL(superblock_zv)
		Z_PARAM_LONG(content_offset)
		Z_PARAM_LONG(pages)
		Z_PARAM_LONG(page_type)
		Z_PARAM_LONG(cluster_type)
	ZEND_PARSE_PARAMETERS_END();
	img = raidkon_ufsr_bindings_image(image_zv);
	if (!img || !raidkon_ufsr_bindings_superblock(superblock_zv, &sb) || !raidkon_ufsr_bindings_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	raidkon_ufsr_freelist_release_chain(
		img, &clusters, &sb, (uint64_t) content_offset, (int) pages, (int) page_type, (int) cluster_type
	);
}

static const zend_function_entry raidkon_ufsr_free_list_allocator_methods[] = {
	ZEND_ME(raidkon_ufsr_free_list_allocator, allocate, arginfo_ufsr_allocator_allocate, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_free_list_allocator, growImage, arginfo_ufsr_allocator_grow_image, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_free_list_allocator, pageChainRanges, arginfo_ufsr_allocator_page_chain_ranges, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_free_list_allocator, releaseChain, arginfo_ufsr_allocator_release_chain, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_freelist_bindings(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "FreeRange", raidkon_ufsr_free_range_methods);
	raidkon_ufsr_free_range_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL | ZEND_ACC_READONLY);
	zend_declare_property_null(raidkon_ufsr_free_range_ce, "start", sizeof("start") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_ufsr_free_range_ce, "end", sizeof("end") - 1, ZEND_ACC_PUBLIC);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "FreeRangeList", raidkon_ufsr_freelist_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "SidecarLocks", raidkon_ufsr_sidecar_locks_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "FreeListAllocator", raidkon_ufsr_free_list_allocator_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}
