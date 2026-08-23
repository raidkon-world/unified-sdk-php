#ifndef RAIDKON_UNIFIED_SPL_FS_POLYFILL_H
#define RAIDKON_UNIFIED_SPL_FS_POLYFILL_H

#include "php.h"

#define RAIDKON_POLYFILL_FS_NS "raidkon\\unified\\polyfill\\fs"

extern zend_class_entry *raidkon_polyfill_fs_spl_file_info_ce;
extern zend_class_entry *raidkon_polyfill_fs_spl_file_object_ce;
extern zend_class_entry *raidkon_polyfill_fs_directory_iterator_ce;
extern zend_class_entry *raidkon_polyfill_fs_filesystem_iterator_ce;
extern zend_class_entry *raidkon_polyfill_fs_recursive_directory_iterator_ce;
extern zend_class_entry *raidkon_polyfill_fs_directory_ce;
extern zend_class_entry *raidkon_polyfill_fs_native_iterator_ce;

void raidkon_unified_spl_fs_polyfill_minit(void);
void raidkon_unified_spl_fs_polyfill_mshutdown(void);

/* После stream_minit: invoke/dispatch/func + EntityDirectoryStream из inc. */
void raidkon_unified_spl_fs_polyfill_late_minit(void);

#endif
