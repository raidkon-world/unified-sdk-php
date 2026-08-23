#ifndef RAIDKON_UNIFIED_ASYNC_H
#define RAIDKON_UNIFIED_ASYNC_H

#include "php.h"

void raidkon_unified_async_minit(int module_number, int module_type);
void raidkon_async_rinit(void);
void raidkon_async_rshutdown(void);
void sb_wire_rinit(void);
void sb_wire_rshutdown(void);

#endif
