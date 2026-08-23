#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_interfaces.h"
#include "exec_interfaces.h"

static zend_class_entry *raidkon_unified_exec_register_interface(const char *fqcn)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, fqcn, NULL);

	return zend_register_internal_interface(&ce);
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
