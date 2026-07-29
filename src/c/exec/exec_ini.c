/*
 * Настройки php.ini, относящиеся к exec-подсистеме.
 *
 * exec.auto_registration_default_parser — при включении (1/on/true) при RINIT
 * автоматически регистрируется парсер shell-команд по умолчанию (см. ExecIniBootstrap).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/info.h"
#include "../extension.h"
#include "../extension_globals.h"
#include "exec_ini.h"

ZEND_EXTERN_MODULE_GLOBALS(raidkon_unified)

PHP_INI_BEGIN()
	STD_PHP_INI_ENTRY("exec.auto_registration_default_parser", "0", PHP_INI_ALL, OnUpdateString, exec_auto_registration_default_parser, zend_raidkon_unified_globals, raidkon_unified_globals)
PHP_INI_END()

void raidkon_unified_exec_php_ini_ginit(zend_raidkon_unified_globals *globals)
{
#if defined(COMPILE_DL_RAIDKON_UNIFIED) && defined(ZTS)
	ZEND_TSRMLS_CACHE_UPDATE();
#endif
	globals->exec_auto_registration_default_parser = NULL;
}

void raidkon_unified_exec_php_ini(int module_number, int module_type)
{
	zend_register_ini_entries_ex(ini_entries, module_number, module_type);
}

void raidkon_unified_exec_php_ini_mshutdown(int module_number, int module_type)
{
	zend_unregister_ini_entries_ex(module_number, module_type);
}

/* Распознаёт типичные «включено» значения ini: 1, on, true (без учёта регистра). */
static bool raidkon_unified_ini_flag_enabled(const char *value)
{
	if (value == NULL || value[0] == '\0') {
		return 0;
	}

	return strcmp(value, "1") == 0
		|| strcasecmp(value, "on") == 0
		|| strcasecmp(value, "true") == 0;
}

bool raidkon_unified_ini_exec_auto_registration_default_parser_enabled(void)
{
	return raidkon_unified_ini_flag_enabled(RAIDKON_UNIFIED_G(exec_auto_registration_default_parser));
}

void raidkon_unified_exec_php_ini_minfo(void)
{
	php_info_print_table_row(
		2,
		"exec.auto_registration_default_parser",
		RAIDKON_UNIFIED_G(exec_auto_registration_default_parser) ? RAIDKON_UNIFIED_G(exec_auto_registration_default_parser) : "0"
	);
}
