#ifndef RAIDKON_UNIFIED_FS_MOUNT_REGISTRY_H
#define RAIDKON_UNIFIED_FS_MOUNT_REGISTRY_H

#include "php.h"

void raidkon_mount_registry_minit(void);
void raidkon_mount_registry_mshutdown(void);
void raidkon_mount_registry_rshutdown(void);

void raidkon_mount_registry_set_primary(const char *path);
void raidkon_mount_registry_clear_primary(void);

/* Explicit registry value or getenv("EMBED_MOUNT"); NULL when unset. */
const char *raidkon_mount_registry_primary(void);
size_t raidkon_mount_registry_primary_len(void);

bool raidkon_mount_path_under_primary(zend_string *path);
bool raidkon_mount_cwd_under_primary(zval *cwd);

#endif
