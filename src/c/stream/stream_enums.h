#ifndef RAIDKON_UNIFIED_STREAM_ENUMS_H
#define RAIDKON_UNIFIED_STREAM_ENUMS_H

#include "php.h"

extern zend_class_entry *raidkon_unified_stream_lock_operation_ce;
extern zend_class_entry *raidkon_unified_stream_crypto_method_ce;
extern zend_class_entry *raidkon_unified_stream_type_ce;

void raidkon_unified_stream_enums_minit(void);
void raidkon_unified_stream_enums_mshutdown(void);

#endif
