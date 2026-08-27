#ifndef RAIDKON_UNIFIED_EXEC_EXECUTE_H
#define RAIDKON_UNIFIED_EXEC_EXECUTE_H

#include "php.h"

extern zend_class_entry *raidkon_unified_exec_execute_ce;
extern zend_class_entry *raidkon_unified_exec_registry_ce;
extern zend_class_entry *raidkon_unified_exec_spec_compiler_ce;

void raidkon_unified_exec_execute_minit(void);
void raidkon_unified_exec_execute_rshutdown(void);
void raidkon_unified_exec_execute_mshutdown(void);

/* proc_open mount argv: [PHP, /container/app/…] → [PHP, launcher, --subprocess-entry, rel…] */
zend_bool raidkon_exec_rewrite_mount_spec_argv(zval *argv);

#endif
