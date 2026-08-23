#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_enum.h"
#include "common.h"
#include "fs.h"

zend_class_entry *raidkon_fs_path_interface_ce;
zend_class_entry *raidkon_fs_entity_interface_ce;
zend_class_entry *raidkon_fs_entity_info_interface_ce;
zend_class_entry *raidkon_fs_fs_interface_ce;
zend_class_entry *raidkon_fs_finder_interface_ce;
zend_class_entry *raidkon_fs_path_info_interface_ce;
zend_class_entry *raidkon_fs_path_iterator_interface_ce;
zend_class_entry *raidkon_fs_alias_registry_interface_ce;
zend_class_entry *raidkon_fs_fs_registry_interface_ce;
zend_class_entry *raidkon_fs_registry_entry_interface_ce;
zend_class_entry *raidkon_fs_registry_files_interface_ce;
zend_class_entry *raidkon_fs_registry_files_mutator_interface_ce;
zend_class_entry *raidkon_fs_stat_info_interface_ce;
zend_class_entry *raidkon_fs_read_option_interface_ce;
zend_class_entry *raidkon_fs_write_option_interface_ce;
zend_class_entry *raidkon_fs_open_option_interface_ce;
zend_class_entry *raidkon_fs_hash_option_interface_ce;
zend_class_entry *raidkon_fs_finder_option_interface_ce;
zend_class_entry *raidkon_fs_entities_option_interface_ce;
zend_class_entry *raidkon_fs_iterator_option_interface_ce;
zend_class_entry *raidkon_fs_dir_option_interface_ce;

zend_class_entry *raidkon_fs_path_mode_ce;
zend_class_entry *raidkon_fs_path_type_ce;
zend_class_entry *raidkon_fs_write_mode_ce;
zend_class_entry *raidkon_fs_write_conflict_policy_ce;
zend_class_entry *raidkon_fs_create_parents_policy_ce;
zend_class_entry *raidkon_fs_atomic_write_strategy_ce;
zend_class_entry *raidkon_fs_registry_entry_type_ce;

static void raidkon_spl_fs_register_string_enum_case(zend_class_entry *ce, const char *case_name, const char *value)
{
	zval backing;
	zend_string *str = zend_string_init(value, strlen(value), 1);

	ZVAL_STR(&backing, str);
	zend_enum_add_case_cstr(ce, case_name, &backing);
	zend_string_release(str);
}

static void raidkon_spl_fs_register_long_enum_case(zend_class_entry *ce, const char *case_name, zend_long value)
{
	zval backing;

	ZVAL_LONG(&backing, value);
	zend_enum_add_case_cstr(ce, case_name, &backing);
	zval_ptr_dtor(&backing);
}

static void raidkon_spl_fs_interfaces_register_enums(void)
{
	zend_class_entry *ce;

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\PathMode", IS_LONG, NULL);
	raidkon_fs_path_mode_ce = ce;
	raidkon_spl_fs_register_long_enum_case(ce, "Lazy", 0);
	raidkon_spl_fs_register_long_enum_case(ce, "LoadFirstCall", 1);

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\PathType", IS_STRING, NULL);
	raidkon_fs_path_type_ce = ce;
	raidkon_spl_fs_register_string_enum_case(ce, "File", "file");
	raidkon_spl_fs_register_string_enum_case(ce, "Dir", "dir");
	raidkon_spl_fs_register_string_enum_case(ce, "Link", "link");
	raidkon_spl_fs_register_string_enum_case(ce, "Fifo", "fifo");
	raidkon_spl_fs_register_string_enum_case(ce, "Char", "char");
	raidkon_spl_fs_register_string_enum_case(ce, "Block", "block");
	raidkon_spl_fs_register_string_enum_case(ce, "Socket", "socket");
	raidkon_spl_fs_register_string_enum_case(ce, "Unknown", "unknown");

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\WriteMode", IS_LONG, NULL);
	raidkon_fs_write_mode_ce = ce;
	raidkon_spl_fs_register_long_enum_case(ce, "Replace", 0);
	raidkon_spl_fs_register_long_enum_case(ce, "Append", 1);

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\WriteConflictPolicy", IS_LONG, NULL);
	raidkon_fs_write_conflict_policy_ce = ce;
	raidkon_spl_fs_register_long_enum_case(ce, "Overwrite", 0);
	raidkon_spl_fs_register_long_enum_case(ce, "FailIfExists", 1);

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\CreateParentsPolicy", IS_LONG, NULL);
	raidkon_fs_create_parents_policy_ce = ce;
	raidkon_spl_fs_register_long_enum_case(ce, "Skip", 0);
	raidkon_spl_fs_register_long_enum_case(ce, "Create", 1);

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\AtomicWriteStrategy", IS_LONG, NULL);
	raidkon_fs_atomic_write_strategy_ce = ce;
	raidkon_spl_fs_register_long_enum_case(ce, "None", 0);
	raidkon_spl_fs_register_long_enum_case(ce, "TempAndRename", 1);

	ce = zend_register_internal_enum("raidkon\\unified\\fs\\interfaces\\RegistryEntryType", IS_STRING, NULL);
	raidkon_fs_registry_entry_type_ce = ce;
	raidkon_spl_fs_register_string_enum_case(ce, "Dir", "dir");
	raidkon_spl_fs_register_string_enum_case(ce, "File", "file");
}

static void raidkon_spl_fs_interfaces_register_interfaces(void)
{
	raidkon_fs_path_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\PathInterface");
	raidkon_fs_entity_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\EntityInterface");
	raidkon_fs_entity_info_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\EntityInfoInterface");
	raidkon_fs_fs_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\FsInterface");
	raidkon_fs_finder_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\FinderInterface");
	raidkon_fs_path_info_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\PathInfoInterface");
	raidkon_fs_path_iterator_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\PathIteratorInterface");
	raidkon_fs_alias_registry_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\AliasRegistryInterface");
	raidkon_fs_fs_registry_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\FsRegistryInterface");
	raidkon_fs_registry_entry_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\RegistryEntryInterface");
	raidkon_fs_registry_files_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\RegistryFilesInterface");
	raidkon_fs_registry_files_mutator_interface_ce = raidkon_spl_fs_register_interface(
		"raidkon\\unified\\fs\\interfaces\\RegistryFilesMutatorInterface");
	raidkon_fs_stat_info_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\StatInfoInterface");
	raidkon_fs_read_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\ReadOptionInterface");
	raidkon_fs_write_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\WriteOptionInterface");
	raidkon_fs_open_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\OpenOptionInterface");
	raidkon_fs_hash_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\HashOptionInterface");
	raidkon_fs_finder_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\FinderOptionInterface");
	raidkon_fs_entities_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\EntitiesOptionInterface");
	raidkon_fs_iterator_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\IteratorOptionInterface");
	raidkon_fs_dir_option_interface_ce = raidkon_spl_fs_register_interface("raidkon\\unified\\fs\\interfaces\\DirOptionInterface");
}

void raidkon_unified_spl_fs_interfaces_minit(void)
{
	raidkon_spl_fs_interfaces_register_enums();
	raidkon_spl_fs_interfaces_register_interfaces();
}

void raidkon_unified_spl_fs_interfaces_mshutdown(void)
{
}
