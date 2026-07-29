#ifndef FS_NATIVE_H
#define FS_NATIVE_H

#include "php.h"

void raidkon_fs_native_minit(void);
void raidkon_fs_native_mshutdown(void);
void raidkon_fs_native_rshutdown(void);

/** Register C internal classes Fs + EntityInfo (after fs/interfaces.inc bootstrap). */
void raidkon_fs_native_register_class_entries(void);
void raidkon_fs_native_attach_interfaces(void);

/** Singleton raidkon\\unified\\fs\\handler\\native\\Fs (implements FsInterface). */
extern zend_class_entry *raidkon_native_fs_ce;

void raidkon_fs_native_handler_zval(zval *out);

bool raidkon_fs_handler_is_native_zval(const zval *handler);

#endif
