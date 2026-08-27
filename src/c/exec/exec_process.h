#ifndef RAIDKON_UNIFIED_EXEC_PROCESS_H
#define RAIDKON_UNIFIED_EXEC_PROCESS_H

#include "php.h"

extern zend_class_entry *raidkon_unified_exec_process_pipes_ce;
extern zend_class_entry *raidkon_unified_exec_execute_process_ce;
extern zend_class_entry *raidkon_unified_exec_execute_response_ce;

void raidkon_unified_exec_process_minit(void);
void raidkon_unified_exec_process_mshutdown(void);

#endif
