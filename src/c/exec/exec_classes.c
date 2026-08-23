/*
 * MINIT-регистрация exec-подсистемы: enums и interfaces в native C.
 *
 * Классы с бизнес-логикой (Execute, parser, polyfill func) пока загружаются
 * через guarded bootstrap (exec_modules.c) после stream/fs.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "exec_classes.h"
#include "exec_enums.h"
#include "exec_interfaces.h"

void raidkon_unified_exec_classes_minit(void)
{
	raidkon_unified_exec_enums_minit();
	raidkon_unified_exec_interfaces_minit();
}

void raidkon_unified_exec_classes_mshutdown(void)
{
	raidkon_unified_exec_interfaces_mshutdown();
	raidkon_unified_exec_enums_mshutdown();
}
