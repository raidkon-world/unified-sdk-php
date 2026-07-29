#ifndef RAIDKON_UNIFIED_BOOTSTRAP_H
#define RAIDKON_UNIFIED_BOOTSTRAP_H

#include "php.h"

void raidkon_unified_bootstrap_rinit(void);
void raidkon_unified_bootstrap_spl_classes(void);

bool raidkon_unified_file_spl_is_bootstrapping(void);
void raidkon_unified_bootstrap_spl_set_bootstrapping(zend_bool value);

static inline void raidkon_unified_bootstrap_spl_classes_unless_bootstrapping(void)
{
	if (!raidkon_unified_file_spl_is_bootstrapping()) {
		raidkon_unified_bootstrap_spl_classes();
	}
}

void raidkon_unified_aliases_try_ini_bootstrap(void);
void raidkon_unified_exec_try_ini_auto_register_parsers(void);
void raidkon_unified_embed_prepare(void);

static inline zend_function *raidkon_unified_lookup_static_method(
	zend_class_entry *ce,
	zend_string *method_name
)
{
	if (!ce) {
		return NULL;
	}
	if (ce->get_static_method) {
		return ce->get_static_method(ce, method_name);
	}
	return zend_std_get_static_method(ce, method_name, NULL);
}

#endif
