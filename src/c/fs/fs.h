#ifndef RAIDKON_UNIFIED_FS_H
#define RAIDKON_UNIFIED_FS_H

#include "fs_ini.h"

void raidkon_unified_fs_minit(int module_number, int module_type);
void raidkon_unified_fs_mshutdown(int module_number, int module_type);
void raidkon_unified_fs_rshutdown(void);
void raidkon_unified_fs_post_deactivate(void);

#endif
