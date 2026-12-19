/*
 * FS subsystem lifecycle: alias/registry/native, bindings (hooks in codeguard-binary).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "fs.h"
#include "fs_ini.h"
#include "mount_registry.h"
#include "internal.h"
#include "api.h"
#include "invoke_meta.h"
#include "registry_files_init.h"
#include "ufsr/ufsr_internal.h"

void raidkon_unified_fs_minit(int module_number, int module_type)
{
	raidkon_unified_fs_php_ini(module_number, module_type);
	raidkon_fs_alias_minit();
	raidkon_mount_registry_minit();
	raidkon_fs_registry_minit();
	raidkon_ufsr_minit();
	raidkon_ufsr_attach_fs_interface();
	raidkon_fs_native_minit();
	raidkon_fs_registry_files_init_register_functions();
	raidkon_fs_binding_register_functions();
	raidkon_unified_fs_polyfill_builtin_minit();
	raidkon_unified_fs_polyfill_late_minit();
	raidkon_unified_file_register_functions();
}

void raidkon_unified_fs_mshutdown(int module_number, int module_type)
{
	raidkon_ufsr_mshutdown();
	raidkon_unified_file_write_policy_mshutdown();
	raidkon_mount_registry_mshutdown();
	raidkon_fs_registry_mshutdown();
	raidkon_fs_native_mshutdown();
	raidkon_fs_alias_mshutdown();
	raidkon_unified_fs_php_ini_mshutdown(module_number, module_type);
}

void raidkon_unified_fs_rshutdown(void)
{
	/* Объекты ещё живы: post_deactivate вызывается после shutdown_executor(),
	 * когда EG(objects_store).object_buckets уже NULL. */
	raidkon_mount_registry_rshutdown();
	raidkon_fs_registry_rshutdown();
	raidkon_fs_native_rshutdown();
	raidkon_fs_alias_rshutdown();
}

void raidkon_unified_fs_post_deactivate(void)
{
}
