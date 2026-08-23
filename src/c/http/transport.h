#ifndef RAIDKON_UNIFIED_HTTP_TRANSPORT_H
#define RAIDKON_UNIFIED_HTTP_TRANSPORT_H

#include "php.h"

zend_object *raidkon_http_transport_fetch(zend_object *request);

void raidkon_unified_http_transport_minit(int module_type);
void raidkon_unified_http_transport_mshutdown(void);
void raidkon_unified_http_transport_rshutdown(void);

#endif
