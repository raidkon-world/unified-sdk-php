#ifndef RAIDKON_FS_REGISTRY_FILES_INIT_H
#define RAIDKON_FS_REGISTRY_FILES_INIT_H

#include "php.h"

void raidkon_fs_registry_files_init_register_functions(void);

zend_result raidkon_fs_registry_files_init_apply(zend_object *fs, zval *registry);

#endif
