#ifndef RAIDKON_UNIFIED_BOOTSTRAP_INTERNAL_H
#define RAIDKON_UNIFIED_BOOTSTRAP_INTERNAL_H

bool raidkon_unified_bootstrap_compile_module(const char *inc_path);

bool raidkon_unified_bootstrap_symbol_exists(const char *lc_name, zend_bool is_function);

bool raidkon_unified_bootstrap_spl_is_bootstrapped(void);
void raidkon_unified_bootstrap_spl_set_bootstrapped(zend_bool value);

bool raidkon_unified_bootstrap_spl_is_bootstrapping_flag(void);
void raidkon_unified_bootstrap_spl_set_bootstrapping(zend_bool value);

#endif
