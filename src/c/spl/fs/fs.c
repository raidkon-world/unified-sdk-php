#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "fs.h"
#include "../../fs/native.h"
#include "polyfill/polyfill.h"

void raidkon_unified_spl_fs_interfaces_minit(void);
void raidkon_unified_spl_fs_interfaces_mshutdown(void);
void raidkon_unified_spl_fs_options_minit(void);
void raidkon_unified_spl_fs_options_mshutdown(void);
void raidkon_unified_spl_fs_registries_minit(void);
void raidkon_unified_spl_fs_registries_mshutdown(void);
void raidkon_unified_spl_fs_path_minit(void);
void raidkon_unified_spl_fs_path_mshutdown(void);
void raidkon_unified_spl_fs_entity_minit(void);
void raidkon_unified_spl_fs_entity_mshutdown(void);
void raidkon_unified_spl_fs_iterators_minit(void);
void raidkon_unified_spl_fs_iterators_mshutdown(void);
void raidkon_unified_spl_fs_registry_files_minit(void);
void raidkon_unified_spl_fs_registry_files_mshutdown(void);
void raidkon_unified_spl_fs_stat_info_minit(void);
void raidkon_unified_spl_fs_stat_info_mshutdown(void);

void raidkon_unified_spl_fs_minit(void)
{
	raidkon_unified_spl_fs_interfaces_minit();
	raidkon_unified_spl_fs_options_minit();
	raidkon_unified_spl_fs_registries_minit();
	raidkon_unified_spl_fs_path_minit();
	raidkon_unified_spl_fs_entity_minit();
	raidkon_unified_spl_fs_iterators_minit();
	raidkon_unified_spl_fs_registry_files_minit();
	raidkon_unified_spl_fs_stat_info_minit();
	raidkon_unified_spl_fs_polyfill_minit();
	raidkon_fs_native_attach_interfaces();
}

void raidkon_unified_spl_fs_mshutdown(void)
{
	raidkon_unified_spl_fs_polyfill_mshutdown();
	raidkon_unified_spl_fs_stat_info_mshutdown();
	raidkon_unified_spl_fs_registry_files_mshutdown();
	raidkon_unified_spl_fs_iterators_mshutdown();
	raidkon_unified_spl_fs_entity_mshutdown();
	raidkon_unified_spl_fs_path_mshutdown();
	raidkon_unified_spl_fs_registries_mshutdown();
	raidkon_unified_spl_fs_options_mshutdown();
	raidkon_unified_spl_fs_interfaces_mshutdown();
}
