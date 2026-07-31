#ifndef RAIDKON_UNIFIED_BOOTSTRAP_INTERNAL_H
#define RAIDKON_UNIFIED_BOOTSTRAP_INTERNAL_H

#include "php.h"

bool raidkon_unified_bootstrap_compile_module(const char *inc_path, int boot_index);

bool raidkon_unified_bootstrap_symbol_exists(const char *lc_name, zend_bool is_function);

bool raidkon_unified_bootstrap_spl_is_bootstrapped(void);
void raidkon_unified_bootstrap_spl_set_bootstrapped(zend_bool value);

bool raidkon_unified_bootstrap_spl_is_bootstrapping_flag(void);
void raidkon_unified_bootstrap_spl_set_bootstrapping(zend_bool value);

#endif
