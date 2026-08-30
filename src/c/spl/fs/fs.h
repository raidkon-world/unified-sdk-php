#ifndef RAIDKON_UNIFIED_SPL_FS_H
#define RAIDKON_UNIFIED_SPL_FS_H

#include "php.h"

void raidkon_unified_spl_fs_minit(void);
void raidkon_unified_spl_fs_mshutdown(void);

/* interfaces */
extern zend_class_entry *raidkon_fs_path_interface_ce;
extern zend_class_entry *raidkon_fs_entity_interface_ce;
extern zend_class_entry *raidkon_fs_entity_info_interface_ce;
extern zend_class_entry *raidkon_fs_fs_interface_ce;
extern zend_class_entry *raidkon_fs_finder_interface_ce;
extern zend_class_entry *raidkon_fs_path_info_interface_ce;
extern zend_class_entry *raidkon_fs_path_iterator_interface_ce;
extern zend_class_entry *raidkon_fs_alias_registry_interface_ce;
extern zend_class_entry *raidkon_fs_fs_registry_interface_ce;
extern zend_class_entry *raidkon_fs_registry_entry_interface_ce;
extern zend_class_entry *raidkon_fs_registry_files_interface_ce;
extern zend_class_entry *raidkon_fs_registry_files_mutator_interface_ce;
extern zend_class_entry *raidkon_fs_stat_info_interface_ce;
extern zend_class_entry *raidkon_fs_read_option_interface_ce;
extern zend_class_entry *raidkon_fs_write_option_interface_ce;
extern zend_class_entry *raidkon_fs_open_option_interface_ce;
extern zend_class_entry *raidkon_fs_hash_option_interface_ce;
extern zend_class_entry *raidkon_fs_finder_option_interface_ce;
extern zend_class_entry *raidkon_fs_entities_option_interface_ce;
extern zend_class_entry *raidkon_fs_iterator_option_interface_ce;
extern zend_class_entry *raidkon_fs_dir_option_interface_ce;

/* enums */
extern zend_class_entry *raidkon_fs_path_mode_ce;
extern zend_class_entry *raidkon_fs_path_type_ce;
extern zend_class_entry *raidkon_fs_write_mode_ce;
extern zend_class_entry *raidkon_fs_write_conflict_policy_ce;
extern zend_class_entry *raidkon_fs_create_parents_policy_ce;
extern zend_class_entry *raidkon_fs_atomic_write_strategy_ce;
extern zend_class_entry *raidkon_fs_registry_entry_type_ce;

/* classes */
extern zend_class_entry *raidkon_fs_path_ce;
extern zend_class_entry *raidkon_fs_path_info_ce;
extern zend_class_entry *raidkon_fs_entity_ce;
extern zend_class_entry *raidkon_fs_entity_info_ce;
extern zend_class_entry *raidkon_fs_finder_ce;
extern zend_class_entry *raidkon_fs_alias_registry_ce;
extern zend_class_entry *raidkon_fs_fs_registry_ce;
extern zend_class_entry *raidkon_fs_stat_info_ce;
extern zend_class_entry *raidkon_fs_registry_entry_ce;
extern zend_class_entry *raidkon_fs_registry_files_ce;
extern zend_class_entry *raidkon_fs_write_option_ce;
extern zend_class_entry *raidkon_fs_read_option_ce;
extern zend_class_entry *raidkon_fs_open_option_ce;
extern zend_class_entry *raidkon_fs_hash_option_ce;
extern zend_class_entry *raidkon_fs_finder_option_ce;
extern zend_class_entry *raidkon_fs_entities_option_ce;
extern zend_class_entry *raidkon_fs_iterator_option_ce;
extern zend_class_entry *raidkon_fs_dir_option_ce;

void raidkon_unified_spl_fs_stat_info_minit(void);
void raidkon_unified_spl_fs_stat_info_mshutdown(void);
extern zend_class_entry *raidkon_fs_filtered_iterator_ce;
extern zend_class_entry *raidkon_fs_list_iterator_ce;
extern zend_class_entry *raidkon_fs_entities_iterator_ce;

zend_class_entry *raidkon_fs_entities_iterator_ce_resolve(void);
zend_class_entry *raidkon_fs_filtered_iterator_ce_resolve(void);

typedef bool (*raidkon_fs_registry_files_collect_fn)(
	zend_string *path,
	bool is_dir,
	int mode,
	int uid,
	int gid,
	uint64_t size_bytes,
	void *ctx
);

bool raidkon_fs_registry_files_collect(
	zend_object *registry_obj,
	raidkon_fs_registry_files_collect_fn fn,
	void *ctx
);

bool raidkon_fs_list_iterator_append_entry_basenames(zval *list_iter, zval *tail);

zend_class_entry *raidkon_fs_list_iterator_lookup_ce(void);

#endif
