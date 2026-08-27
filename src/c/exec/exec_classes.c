/*
 * MINIT-регистрация exec-подсистемы: enums, interfaces и C-native классы.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "exec_classes.h"
#include "exec_enums.h"
#include "exec_interfaces.h"
#include "exec_parser.h"
#include "exec_models.h"
#include "exec_process.h"
#include "exec_execute.h"
#include "exec_polyfill_func.h"
#include "exec_polyfill_aux.h"

void raidkon_unified_exec_polyfill_native_minit(void);
void raidkon_unified_exec_polyfill_native_mshutdown(void);

void raidkon_unified_exec_classes_minit(void)
{
	raidkon_unified_exec_enums_minit();
	raidkon_unified_exec_interfaces_minit();
	raidkon_unified_exec_parser_minit();
	raidkon_unified_exec_models_minit();
	raidkon_unified_exec_process_minit();
	raidkon_unified_exec_polyfill_native_minit();
	raidkon_unified_exec_polyfill_aux_minit();
	raidkon_unified_exec_execute_minit();
	raidkon_unified_exec_polyfill_func_minit();
}

void raidkon_unified_exec_classes_mshutdown(void)
{
	raidkon_unified_exec_polyfill_native_mshutdown();
}
