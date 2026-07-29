/*
 * Socket bridge php.ini: raidkon.unified.socket_bridge.ping_interval.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/info.h"
#include "../extension.h"
#include "../extension_globals.h"
#include "socket_bridge_ini.h"

ZEND_EXTERN_MODULE_GLOBALS(raidkon_unified)

PHP_INI_BEGIN()
	STD_PHP_INI_ENTRY("raidkon.unified.socket_bridge.ping_interval", "30", PHP_INI_ALL, OnUpdateLong, socket_bridge_ping_interval, zend_raidkon_unified_globals, raidkon_unified_globals)
PHP_INI_END()

void raidkon_unified_socket_bridge_php_ini_ginit(zend_raidkon_unified_globals *globals)
{
#if defined(COMPILE_DL_RAIDKON_UNIFIED) && defined(ZTS)
	ZEND_TSRMLS_CACHE_UPDATE();
#endif
	globals->socket_bridge_ping_interval = 30;
}

void raidkon_unified_socket_bridge_php_ini(int module_number, int module_type)
{
	zend_register_ini_entries_ex(ini_entries, module_number, module_type);
}

void raidkon_unified_socket_bridge_php_ini_mshutdown(int module_number, int module_type)
{
	zend_unregister_ini_entries_ex(module_number, module_type);
}

void raidkon_unified_socket_bridge_php_ini_minfo(void)
{
	php_info_print_table_row(2, "raidkon.unified.socket_bridge.ping_interval", ZEND_LONG_FMT, RAIDKON_UNIFIED_G(socket_bridge_ping_interval));
}
