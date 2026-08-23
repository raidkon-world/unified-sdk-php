/*
 * Жизненный цикл exec-подсистемы на этапах MINIT/MShutdown модуля raidkon_unified.
 *
 * MINIT: регистрация php.ini, установка override'ов внутренних exec-функций PHP,
 *        PHP-биндинг raidkon_unified_exec_native.
 * MShutdown: снятие override'ов и отмена регистрации ini-записей.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "exec.h"
#include "exec_ini.h"
#include "exec_internal.h"
#include "exec_classes.h"
#include "process_resource.h"

void raidkon_unified_exec_minit(int module_number, int module_type)
{
	raidkon_unified_exec_php_ini(module_number, module_type);
	raidkon_unified_process_resource_minit();
	raidkon_unified_exec_classes_minit();
	raidkon_unified_exec_override_minit();
	raidkon_unified_exec_register_functions(module_number);
	raidkon_unified_process_resource_register_functions(module_number);
}

void raidkon_unified_exec_mshutdown(int module_number, int module_type)
{
	raidkon_unified_exec_override_mshutdown();
	raidkon_unified_exec_classes_mshutdown();
	raidkon_unified_process_resource_mshutdown();
	raidkon_unified_exec_php_ini_mshutdown(module_number, module_type);
}
