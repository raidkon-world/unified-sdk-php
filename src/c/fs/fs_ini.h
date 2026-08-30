#ifndef RAIDKON_UNIFIED_FS_INI_H
#define RAIDKON_UNIFIED_FS_INI_H

#include "php.h"

struct _zend_raidkon_unified_globals;

void raidkon_unified_fs_php_ini_ginit(struct _zend_raidkon_unified_globals *globals);
void raidkon_unified_fs_php_ini(int module_number, int module_type);
void raidkon_unified_fs_php_ini_mshutdown(int module_number, int module_type);
void raidkon_unified_fs_php_ini_minfo(void);

bool raidkon_unified_ini_auto_bootstrap_enabled(void);

void raidkon_unified_fs_apply_chdir_ini(void);

void raidkon_unified_aliases_try_ini_bootstrap(void);

#endif
