#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/info.h"
#include "../extension.h"
#include "service_bridge.h"
#include "internal.h"
#include "socket_bridge_ini.h"
#include "../async/async.h"

void raidkon_unified_service_bridge_minit(int module_number, int module_type)
{
	raidkon_unified_socket_bridge_php_ini(module_number, module_type);
	raidkon_unified_service_bridge_register_classes(module_number);
}

void raidkon_unified_service_bridge_rinit(void)
{
	sb_wire_rinit();
}

void raidkon_unified_service_bridge_rshutdown(void)
{
	sb_wire_rshutdown();
}

void raidkon_unified_service_bridge_mshutdown(int module_number, int module_type)
{
	(void) module_number;
	(void) module_type;

	if (sb_client_pool) {
		zend_hash_destroy(sb_client_pool);
		pefree(sb_client_pool, 1);
		sb_client_pool = NULL;
	}
}

void raidkon_unified_service_bridge_minfo(void)
{
	php_info_print_table_start();
	php_info_print_table_header(2, "service_bridge", "enabled");
	php_info_print_table_end();
	raidkon_unified_socket_bridge_php_ini_minfo();
}
