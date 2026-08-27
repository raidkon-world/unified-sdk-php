/*
 * FS-related php.ini entries: fs.alias, fs.auto_bootstrap.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/info.h"
#include "../extension.h"
#include "../extension_globals.h"
#include "fs_ini.h"

ZEND_EXTERN_MODULE_GLOBALS(raidkon_unified)

PHP_INI_BEGIN()
	STD_PHP_INI_ENTRY("fs.alias.name", "", PHP_INI_ALL, OnUpdateString, alias_name, zend_raidkon_unified_globals, raidkon_unified_globals)
	STD_PHP_INI_ENTRY("fs.alias.dest", "", PHP_INI_ALL, OnUpdateString, alias_dest, zend_raidkon_unified_globals, raidkon_unified_globals)
	STD_PHP_INI_ENTRY("fs.auto_bootstrap", "0", PHP_INI_ALL, OnUpdateString, auto_bootstrap, zend_raidkon_unified_globals, raidkon_unified_globals)
	STD_PHP_INI_ENTRY("fs.chdir", "", PHP_INI_ALL, OnUpdateString, fs_chdir, zend_raidkon_unified_globals, raidkon_unified_globals)
PHP_INI_END()

void raidkon_unified_fs_php_ini_ginit(zend_raidkon_unified_globals *globals)
{
#if defined(COMPILE_DL_RAIDKON_UNIFIED) && defined(ZTS)
	ZEND_TSRMLS_CACHE_UPDATE();
#endif
	globals->alias_name = NULL;
	globals->alias_dest = NULL;
	globals->auto_bootstrap = NULL;
	globals->fs_chdir = NULL;
}

void raidkon_unified_fs_php_ini(int module_number, int module_type)
{
	zend_register_ini_entries_ex(ini_entries, module_number, module_type);
}

void raidkon_unified_fs_php_ini_mshutdown(int module_number, int module_type)
{
	zend_unregister_ini_entries_ex(module_number, module_type);
}

static bool raidkon_unified_ini_flag_enabled(const char *value)
{
	if (value == NULL || value[0] == '\0') {
		return 0;
	}

	return strcmp(value, "1") == 0
		|| strcasecmp(value, "on") == 0
		|| strcasecmp(value, "true") == 0;
}

bool raidkon_unified_ini_auto_bootstrap_enabled(void)
{
	return raidkon_unified_ini_flag_enabled(RAIDKON_UNIFIED_G(auto_bootstrap));
}

void raidkon_unified_fs_php_ini_minfo(void)
{
	php_info_print_table_row(2, "fs.alias.name", RAIDKON_UNIFIED_G(alias_name) ? RAIDKON_UNIFIED_G(alias_name) : "");
	php_info_print_table_row(2, "fs.alias.dest", RAIDKON_UNIFIED_G(alias_dest) ? RAIDKON_UNIFIED_G(alias_dest) : "");
}
