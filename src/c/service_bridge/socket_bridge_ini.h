#ifndef RAIDKON_UNIFIED_SOCKET_BRIDGE_INI_H
#define RAIDKON_UNIFIED_SOCKET_BRIDGE_INI_H

#include "php.h"

struct _zend_raidkon_unified_globals;

void raidkon_unified_socket_bridge_php_ini_ginit(struct _zend_raidkon_unified_globals *globals);
void raidkon_unified_socket_bridge_php_ini(int module_number, int module_type);
void raidkon_unified_socket_bridge_php_ini_mshutdown(int module_number, int module_type);
void raidkon_unified_socket_bridge_php_ini_minfo(void);

#endif
