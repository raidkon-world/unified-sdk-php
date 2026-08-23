#ifndef RAIDKON_UNIFIED_EXEC_ENUMS_H
#define RAIDKON_UNIFIED_EXEC_ENUMS_H

#include "php.h"

extern zend_class_entry *raidkon_unified_exec_mode_ce;
extern zend_class_entry *raidkon_unified_exec_scheduler_priority_ce;
extern zend_class_entry *raidkon_unified_exec_process_state_ce;
extern zend_class_entry *raidkon_unified_exec_parser_run_type_ce;
extern zend_class_entry *raidkon_unified_exec_parser_part_type_ce;

void raidkon_unified_exec_enums_minit(void);
void raidkon_unified_exec_enums_mshutdown(void);

#endif
