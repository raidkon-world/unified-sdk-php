#ifndef RAIDKON_UNIFIED_SERVICE_BRIDGE_H
#define RAIDKON_UNIFIED_SERVICE_BRIDGE_H

#include "php.h"

void raidkon_unified_service_bridge_minit(int module_number, int module_type);
void raidkon_unified_service_bridge_mshutdown(int module_number, int module_type);
void raidkon_unified_service_bridge_rinit(void);
void raidkon_unified_service_bridge_rshutdown(void);
void raidkon_unified_service_bridge_minfo(void);

void raidkon_unified_service_bridge_register_classes(int module_number);

#endif
