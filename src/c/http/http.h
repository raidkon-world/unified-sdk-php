#ifndef RAIDKON_UNIFIED_HTTP_H
#define RAIDKON_UNIFIED_HTTP_H

#include "php.h"
#include "../raidkon_php_compat.h"

void raidkon_unified_http_minit(void);
void raidkon_unified_http_mshutdown(void);
void raidkon_unified_http_rshutdown(void);

extern zend_class_entry *raidkon_http_abort_signal_ce;
extern zend_class_entry *raidkon_http_init_options_ce;
extern zend_class_entry *raidkon_http_request_ce;
extern zend_class_entry *raidkon_http_response_ce;

#endif
