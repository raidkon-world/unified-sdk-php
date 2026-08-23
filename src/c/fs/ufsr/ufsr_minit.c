#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../stream/stream_interfaces.h"
#include "Zend/zend_exceptions.h"

/* Wire — static helpers exposed for PHP compatibility */
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_wire_u64le, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_wire_pack_u64le, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, value, IS_LONG, 0)
ZEND_END_ARG_INFO()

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

static const zend_function_entry raidkon_ufsr_wire_methods[] = {
	ZEND_ME(raidkon_ufsr_wire, u64le, arginfo_raidkon_ufsr_wire_u64le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_wire, packU64le, arginfo_raidkon_ufsr_wire_pack_u64le, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static void raidkon_ufsr_register_constants_class(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Constants", NULL);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}

static void raidkon_ufsr_register_wire_class(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Wire", raidkon_ufsr_wire_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}

static void raidkon_ufsr_register_stub_class(const char *name)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, name, NULL);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_freelist_total, 0, 3, IS_DOUBLE, 0)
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

	img = raidkon_ufsr_image_from_zval(image_zv);
	if (!img) {
		RETURN_DOUBLE(0);
	}
	if (!raidkon_ufsr_zval_to_superblock(superblock_zv, &sb)) {
		RETURN_THROWS();
	}
	if (!raidkon_ufsr_zval_to_clusters(clusters_zv, &clusters)) {
		RETURN_THROWS();
	}
	{
		double total = (double) raidkon_ufsr_freelist_total_free_bytes(img, &clusters, &sb);

		raidkon_ufsr_clusters_free(&clusters);
		RETURN_DOUBLE(total);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_packer_pack, 0, 2, raidkon\\unified\\fs\\provider\\ufsr\\Superblock, 0)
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

	img = raidkon_ufsr_image_from_zval(image_zv);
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

static const zend_function_entry raidkon_ufsr_freelist_methods[] = {
	ZEND_ME(raidkon_ufsr_free_range_list, totalFreeBytes, arginfo_raidkon_ufsr_freelist_total, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

static const zend_function_entry raidkon_ufsr_packer_methods[] = {
	ZEND_ME(raidkon_ufsr_image_packer, pack, arginfo_raidkon_ufsr_packer_pack, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_writer_classes(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "FreeRangeList", raidkon_ufsr_freelist_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ImagePacker", raidkon_ufsr_packer_methods);
	zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);

	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "DirectoryWriter");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "IndexWriter");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "PayloadWriter");
}

void raidkon_ufsr_minit(void)
{
	raidkon_ufsr_register_constants_class();
	raidkon_ufsr_register_wire_class();
	raidkon_ufsr_register_format_classes();
	raidkon_ufsr_register_image_class();
	raidkon_ufsr_register_fs_class();
	raidkon_ufsr_register_mutator_class();
	raidkon_ufsr_register_content_stream_class();
	raidkon_ufsr_register_writer_classes();
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "InternalPath");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "PathHasher");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "PageLayout");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "ChildRecord");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "DirectoryReader");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "IndexBuckets");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "IndexReader");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "PathResolver");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "PayloadReader");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "ResolvedEntry");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "PackSession");
	raidkon_ufsr_register_stub_class(RAIDKON_UFSR_NS "EntityInfo");
}

void raidkon_ufsr_mshutdown(void)
{
}

void raidkon_ufsr_late_minit(void)
{
	if (raidkon_ufsr_content_stream_ce && raidkon_unified_stream_interface_ce) {
		zend_class_implements(raidkon_ufsr_content_stream_ce, 1, raidkon_unified_stream_interface_ce);
	}
}
