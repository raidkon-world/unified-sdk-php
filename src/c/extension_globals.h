#ifndef RAIDKON_UNIFIED_EXTENSION_GLOBALS_H
#define RAIDKON_UNIFIED_EXTENSION_GLOBALS_H

ZEND_BEGIN_MODULE_GLOBALS(raidkon_unified)
	char *alias_name;
	char *alias_dest;
	char *fs_chdir;
	char *auto_bootstrap;
	char *exec_auto_registration_default_parser;
	zend_long socket_bridge_ping_interval;
ZEND_END_MODULE_GLOBALS(raidkon_unified)

#endif
