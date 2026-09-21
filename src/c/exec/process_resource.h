#ifndef RAIDKON_UNIFIED_PROCESS_RESOURCE_H
#define RAIDKON_UNIFIED_PROCESS_RESOURCE_H

#include "php.h"

#define RAIDKON_EXECUTE_PROCESS_INTERFACE "raidkon\\unified\\exec\\interfaces\\ExecuteProcessInterface"

void raidkon_unified_process_resource_minit(void);
void raidkon_unified_process_resource_mshutdown(void);

bool raidkon_unified_process_validate_handler(zend_object *handler, char *error, size_t error_size);

zend_resource *raidkon_unified_process_resource_create(zend_object *handler);

bool raidkon_unified_process_resource_is(zval *value);

zend_object *raidkon_unified_process_resource_get_handler(zval *value);

void raidkon_unified_process_resource_mark_closed(zval *value);
void raidkon_unified_process_resource_mark_release_decision(zval *value, bool release);

void raidkon_unified_process_resource_mark_orphan_retained(zval *value);

void raidkon_unified_process_resource_clear_handler(zval *value);

void raidkon_unified_process_resource_defer_handler_release(zend_object *handler);

void raidkon_unified_process_resource_flush_deferred_handler_releases(void);

void raidkon_unified_process_resource_flush_deferred_destroys(void);

void raidkon_unified_process_resource_destroy(zval *value);

void raidkon_unified_process_resource_release_handler(zend_object *handler);

void raidkon_unified_process_resource_release_handler_now(zend_object *handler);

void raidkon_unified_process_resource_register_functions(int module_number);

#endif
