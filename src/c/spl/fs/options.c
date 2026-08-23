#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_entities_option_ce;
zend_class_entry *raidkon_fs_iterator_option_ce;
zend_class_entry *raidkon_fs_write_option_ce;
zend_class_entry *raidkon_fs_read_option_ce;
zend_class_entry *raidkon_fs_open_option_ce;
zend_class_entry *raidkon_fs_hash_option_ce;
zend_class_entry *raidkon_fs_finder_option_ce;
zend_class_entry *raidkon_fs_dir_option_ce;
zend_class_entry *raidkon_fs_stat_info_ce;
zend_class_entry *raidkon_fs_registry_entry_ce;
zend_class_entry *raidkon_fs_registry_files_ce;

PHP_METHOD(EntitiesOption, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

PHP_METHOD(EntitiesOption, getFilter)
{
	RETURN_NULL();
}

PHP_METHOD(EntitiesOption, createIteratorOptions)
{
	object_init_ex(return_value, raidkon_fs_iterator_option_ce);
}

static const zend_function_entry raidkon_fs_entities_option_methods[] = {
	PHP_ME(EntitiesOption, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesOption, getFilter, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesOption, createIteratorOptions, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(IteratorOption, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

static const zend_function_entry raidkon_fs_iterator_option_methods[] = {
	PHP_ME(IteratorOption, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_options_minit(void)
{
	raidkon_fs_entities_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\EntitiesOption", raidkon_fs_entities_option_methods);
	zend_class_implements(raidkon_fs_entities_option_ce, 1, raidkon_fs_entities_option_interface_ce);

	raidkon_fs_iterator_option_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\IteratorOption", raidkon_fs_iterator_option_methods);
	zend_class_implements(raidkon_fs_iterator_option_ce, 1, raidkon_fs_iterator_option_interface_ce);

	raidkon_fs_write_option_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\WriteOption", NULL);
	zend_class_implements(raidkon_fs_write_option_ce, 1, raidkon_fs_write_option_interface_ce);

	raidkon_fs_read_option_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\ReadOption", NULL);
	zend_class_implements(raidkon_fs_read_option_ce, 1, raidkon_fs_read_option_interface_ce);
	raidkon_fs_open_option_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\OpenOption", NULL);
	zend_class_implements(raidkon_fs_open_option_ce, 1, raidkon_fs_open_option_interface_ce);
	raidkon_fs_hash_option_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\HashOption", NULL);
	zend_class_implements(raidkon_fs_hash_option_ce, 1, raidkon_fs_hash_option_interface_ce);
	raidkon_fs_finder_option_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\FinderOption", NULL);
	zend_class_implements(raidkon_fs_finder_option_ce, 1, raidkon_fs_finder_option_interface_ce);
	raidkon_fs_dir_option_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\DirOption", NULL);
	zend_class_implements(raidkon_fs_dir_option_ce, 1, raidkon_fs_dir_option_interface_ce);
	raidkon_fs_stat_info_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\StatInfo", NULL);
	zend_class_implements(raidkon_fs_stat_info_ce, 1, raidkon_fs_stat_info_interface_ce);
	raidkon_fs_registry_entry_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\RegistryEntry", NULL);
	zend_class_implements(raidkon_fs_registry_entry_ce, 1, raidkon_fs_registry_entry_interface_ce);
	raidkon_fs_registry_files_ce = raidkon_spl_fs_register_final_class("raidkon\\unified\\fs\\RegistryFiles", NULL);
	zend_class_implements(raidkon_fs_registry_files_ce, 1, raidkon_fs_registry_files_interface_ce);
}

void raidkon_unified_spl_fs_options_mshutdown(void)
{
}
