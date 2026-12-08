#ifndef PHP_RAIDKON_UNIFIED_H
#define PHP_RAIDKON_UNIFIED_H

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

extern zend_module_entry raidkon_unified_module_entry;
#define phpext_raidkon_unified_ptr &raidkon_unified_module_entry

/* Версия приходит из VERSION через configure (src/config.m4).
 * Фолбэк — для сборок без autoconf (например, ручной gcc-прогон в тестах). */
#ifndef PHP_RAIDKON_UNIFIED_VERSION
#define PHP_RAIDKON_UNIFIED_VERSION "dev"
#endif
#define PHP_RAIDKON_UNIFIED_EXTNAME "raidkon_unified"

#ifdef ZTS
#define RAIDKON_UNIFIED_G(v) TSRMG(raidkon_unified_globals_id, zend_raidkon_unified_globals *, v)
#else
#define RAIDKON_UNIFIED_G(v) (raidkon_unified_globals.v)
#endif

PHP_MINIT_FUNCTION(raidkon_unified);
PHP_MSHUTDOWN_FUNCTION(raidkon_unified);
PHP_RINIT_FUNCTION(raidkon_unified);
PHP_RSHUTDOWN_FUNCTION(raidkon_unified);
PHP_MINFO_FUNCTION(raidkon_unified);

PHP_FUNCTION(raidkon_unified_version);

#endif
