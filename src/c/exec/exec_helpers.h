#ifndef RAIDKON_UNIFIED_EXEC_HELPERS_H
#define RAIDKON_UNIFIED_EXEC_HELPERS_H

#include "php.h"
#include "Zend/zend_API.h"
#include "Zend/zend_enum.h"
#include "Zend/zend_exceptions.h"
#include "exec_enums.h"
#include "exec_internal.h"

zend_class_entry *raidkon_exec_lookup_class(const char *fqcn);

zend_result raidkon_exec_call_static(
	zend_class_entry *ce,
	const char *method,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

zend_function *raidkon_exec_lookup_method(zend_class_entry *ce, const char *method);

zend_result raidkon_exec_call_user(const char *fqfn, zval *args, uint32_t num_args, zval *return_value);

zend_object *raidkon_exec_enum_case(zend_class_entry *ce, const char *case_name);

zend_object *raidkon_exec_enum_case_long(zend_class_entry *ce, zend_long value);

void raidkon_exec_throw(const char *exception_fqcn, const char *message);

zend_class_entry *raidkon_exec_register_final_class(const char *fqcn, const zend_function_entry *methods);

zend_class_entry *raidkon_exec_register_class(const char *fqcn, const zend_function_entry *methods);

void raidkon_exec_copy_property(zend_object *obj, const char *name, zval *value);

zval *raidkon_exec_read_property(zend_object *obj, const char *name);

void raidkon_exec_drain_deferred_php_shutdowns(void);

void raidkon_unified_flush_deferred_process_resources(void);

void raidkon_exec_diag(const char *event);

bool raidkon_exec_php_bridge_eval_is_active(void);

bool raidkon_exec_is_embed_host_env(void);

bool raidkon_exec_proc_open_cwd_is_virtual_mount(const zval *cwd);

void raidkon_exec_reset_embed_epoch_state(void);

/* Documented embed proc epoch boundaries (see embedhost.EpochBoundary in Go). */
void raidkon_exec_begin_embed_proc_epoch(void);

void raidkon_exec_end_embed_proc_epoch(bool flush_handler_releases);

void raidkon_exec_end_embed_request_epoch(void);

void raidkon_exec_request_ufsr_recover_after_embed_proc_epoch(void);

void raidkon_exec_drain_deferred_ufsr_recover(void);

void raidkon_exec_after_native_subprocess_close(void);

bool raidkon_exec_orphan_registry_is_empty(void);

void raidkon_unified_exec_notify_pipe_closed(zend_object *stream);

/* stub-ufsr-prebin: resolve bundle phpbin from EMBED_UFSR_PATH (incl. .tmp work copy). */
zend_string *raidkon_exec_resolve_launcher_from_embed_ufsr(void);

#endif
