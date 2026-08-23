#ifndef RAIDKON_UNIFIED_SPL_RULE_H
#define RAIDKON_UNIFIED_SPL_RULE_H

#include "php.h"

void raidkon_unified_spl_rule_minit(void);
void raidkon_unified_spl_rule_mshutdown(void);

extern zend_class_entry *raidkon_unified_exceptions_rule_ce;

#endif
