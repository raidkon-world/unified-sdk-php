#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_interfaces.h"
#include "exec_interfaces.h"

zend_class_entry *raidkon_unified_exec_interface_registry_ce;
zend_class_entry *raidkon_unified_exec_process_handle_interface_ce;
zend_class_entry *raidkon_unified_exec_process_pipes_interface_ce;
zend_class_entry *raidkon_unified_exec_execute_process_interface_ce;
zend_class_entry *raidkon_unified_exec_execute_response_interface_ce;
zend_class_entry *raidkon_unified_exec_base_process_interface_ce;

static zend_class_entry *raidkon_unified_exec_register_interface(const char *fqcn)
{
	zend_class_entry ce;
	zend_class_entry *registered;

	INIT_CLASS_ENTRY(ce, fqcn, NULL);

	registered = zend_register_internal_interface(&ce);
	if (strcmp(fqcn, "raidkon\\unified\\exec\\interfaces\\ExecuteInterfaceRegistry") == 0) {
		raidkon_unified_exec_interface_registry_ce = registered;
	}
	if (strcmp(fqcn, "raidkon\\unified\\exec\\interfaces\\ProcessHandleInterface") == 0) {
		raidkon_unified_exec_process_handle_interface_ce = registered;
	}
	if (strcmp(fqcn, "raidkon\\unified\\exec\\interfaces\\ProcessPipesInterface") == 0) {
		raidkon_unified_exec_process_pipes_interface_ce = registered;
	}
	if (strcmp(fqcn, "raidkon\\unified\\exec\\interfaces\\ExecuteProcessInterface") == 0) {
		raidkon_unified_exec_execute_process_interface_ce = registered;
	}
	if (strcmp(fqcn, "raidkon\\unified\\exec\\interfaces\\ExecuteResponseInterface") == 0) {
		raidkon_unified_exec_execute_response_interface_ce = registered;
	}
	if (strcmp(fqcn, "raidkon\\unified\\polyfill\\exec\\interfaces\\BaseProcessInterface") == 0) {
		raidkon_unified_exec_base_process_interface_ce = registered;
	}

	return registered;
}

void raidkon_unified_exec_interfaces_minit(void)
{
	raidkon_unified_exec_register_interface("raidkon\\unified\\exec\\interfaces\\ParseCommandInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\exec\\interfaces\\ProcessHandleInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\exec\\interfaces\\ProcessPipesInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\exec\\interfaces\\ExecuteProcessInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\exec\\interfaces\\ExecuteResponseInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\exec\\interfaces\\ExecuteInterfaceRegistry");
	raidkon_unified_exec_register_interface("raidkon\\unified\\polyfill\\exec\\interfaces\\BaseProcessInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\polyfill\\exec\\interfaces\\OrphanReleaseHookInterface");
	raidkon_unified_exec_register_interface("raidkon\\unified\\polyfill\\exec\\interfaces\\NativeBackedProcInterface");
}

void raidkon_unified_exec_interfaces_mshutdown(void)
{
}
