/*
 * Guarded bootstrap exec inc-модулей (RINIT fallback после stream/fs).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "exec_modules.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	const char *path;
	const char *guard_lc;
	zend_bool is_function;
} raidkon_unified_exec_bootstrap_module;

static const raidkon_unified_exec_bootstrap_module raidkon_unified_exec_bootstrap_modules[] = {
	{"exec/ExecuteMode.inc", "raidkon\\unified\\exec\\executemode", 0},
	{"exec/SchedulerPriority.inc", "raidkon\\unified\\exec\\schedulerpriority", 0},
	{"exec/Option.inc", "raidkon\\unified\\exec\\option", 0},
	{"exec/parser/RunType.inc", "raidkon\\unified\\exec\\parser\\runtype", 0},
	{"exec/parser/ExecutePartType.inc", "raidkon\\unified\\exec\\parser\\executeparttype", 0},
	{"exec/parser/ExecutePart.inc", "raidkon\\unified\\exec\\parser\\executepart", 0},
	{"exec/parser/ExecuteOperator.inc", "raidkon\\unified\\exec\\parser\\executeoperator", 0},
	{"exec/parser/ExecuteCombinate.inc", "raidkon\\unified\\exec\\parser\\executecombinate", 0},
	{"exec/parser/CommandParser.inc", "raidkon\\unified\\exec\\parser\\commandparser", 0},
	{"exec/parser/ExecuteParser.inc", "raidkon\\unified\\exec\\parser\\executeparser", 0},
	{"exec/parser/ExecuteCommand.inc", "raidkon\\unified\\exec\\parser\\executecommand", 0},
	{"exec/interfaces/ParseCommandInterface.php", "raidkon\\unified\\exec\\interfaces\\parsecommandinterface", 0},
	{"exec/parser/php/ArgvParser.inc", "raidkon\\unified\\exec\\parser\\php\\argvparser", 0},
	{"exec/parser/php/Command.inc", "raidkon\\unified\\exec\\parser\\php\\command", 0},
	{"exec/parser/php/ParserCommand.inc", "raidkon\\unified\\exec\\parser\\php\\parsercommand", 0},
	{"exec/parser/ParseCommandRegistry.inc", "raidkon\\unified\\exec\\parser\\parsecommandregistry", 0},
	{"exec/parser/CommandTree.inc", "raidkon\\unified\\exec\\parser\\commandtree", 0},
	{"exec/parser/ExecIniBootstrap.inc", "raidkon_unified_exec_try_ini_auto_register_parsers", 1},
	{"exec/ExecuteSpec.inc", "raidkon\\unified\\exec\\executespec", 0},
	{"exec/ExecuteSpecCompiler.inc", "raidkon\\unified\\exec\\executespeccompiler", 0},
	{"exec/ProcessState.inc", "raidkon\\unified\\exec\\processstate", 0},
	{"exec/ProcessStatus.inc", "raidkon\\unified\\exec\\processstatus", 0},
	{"exec/ProcessIoDescriptor.inc", NULL, 0},
	{"exec/interfaces/ProcessHandleInterface.php", "raidkon\\unified\\exec\\interfaces\\processhandleinterface", 0},
	{"exec/interfaces/ProcessPipesInterface.php", "raidkon\\unified\\exec\\interfaces\\processpipesinterface", 0},
	{"exec/ProcessPipes.inc", "raidkon\\unified\\exec\\processpipes", 0},
	{"exec/interfaces/ExecuteProcessInterface.php", "raidkon\\unified\\exec\\interfaces\\executeprocessinterface", 0},
	{"exec/interfaces/ExecuteResponseInterface.php", "raidkon\\unified\\exec\\interfaces\\executeresponseinterface", 0},
	{"polyfill/exec/interfaces/BaseProcessInterface.inc", "raidkon\\unified\\polyfill\\exec\\interfaces\\baseprocessinterface", 0},
	{"polyfill/exec/interfaces/OrphanReleaseHookInterface.inc", "raidkon\\unified\\polyfill\\exec\\interfaces\\orphanreleasehookinterface", 0},
	{"exec/ExecuteProcess.inc", "raidkon\\unified\\exec\\executeprocess", 0},
	{"exec/ExecuteResponse.inc", "raidkon\\unified\\exec\\executeresponse", 0},
	{"exec/ExecuteRegisterEvent.inc", "raidkon\\unified\\exec\\executeregisterevent", 0},
	{"exec/ExecuteRegisterResult.inc", "raidkon\\unified\\exec\\executeregisterresult", 0},
	{"exec/ExecuteRegisterDispatch.inc", "raidkon\\unified\\exec\\executeregisterdispatch", 0},
	{"exec/interfaces/ExecuteInterfaceRegistry.php", "raidkon\\unified\\exec\\interfaces\\executeinterfaceregistry", 0},
	{"exec/ExecuteRegistry.inc", "raidkon\\unified\\exec\\executeregistry", 0},
	{"polyfill/exec/Native.inc", "raidkon\\unified\\polyfill\\exec\\native", 0},
	{"polyfill/exec/interfaces/NativeBackedProcInterface.php", "raidkon\\unified\\polyfill\\exec\\interfaces\\nativebackedprocinterface", 0},
	{"polyfill/exec/NativeProxy.inc", "raidkon\\unified\\polyfill\\exec\\nativeproxy", 0},
	{"exec/Execute.inc", "raidkon\\unified\\exec\\execute", 0},
	{"polyfill/exec/PopenRegistry.inc", "raidkon\\unified\\polyfill\\exec\\popenregistry", 0},
	{"polyfill/exec/ProcPipeOrphanRegistry.inc", "raidkon\\unified\\polyfill\\exec\\procpipeorphanregistry", 0},
	{"polyfill/exec/toResource.inc", "raidkon\\unified\\polyfill\\exec\\toresource", 1},
	{"polyfill/exec/func_internal.inc", "raidkon\\unified\\polyfill\\exec\\commandarg", 1},
	{"polyfill/exec/func.inc", "raidkon\\unified\\polyfill\\exec\\exec", 1},
	{NULL, NULL, 0},
};

bool raidkon_unified_exec_is_loaded(void)
{
	return raidkon_unified_bootstrap_symbol_exists(
		"raidkon\\unified\\exec\\executeregistry",
		0
	);
}

size_t raidkon_unified_exec_module_count(void)
{
	size_t count = 0;

	while (raidkon_unified_exec_bootstrap_modules[count].path != NULL) {
		count++;
	}

	return count;
}

bool raidkon_unified_exec_load_modules(const char *prefix)
{
	char inc_path[512];

	if (prefix == NULL || prefix[0] == '\0') {
		return 0;
	}

	for (int m = 0; raidkon_unified_exec_bootstrap_modules[m].path != NULL; m++) {
		const raidkon_unified_exec_bootstrap_module *module = &raidkon_unified_exec_bootstrap_modules[m];

		if (
			module->guard_lc != NULL
			&& raidkon_unified_bootstrap_symbol_exists(module->guard_lc, module->is_function)
		) {
			continue;
		}

		snprintf(inc_path, sizeof(inc_path), "%s%s", prefix, module->path);
		if (!raidkon_unified_bootstrap_compile_module(inc_path)) {
			return 0;
		}
	}

	return 1;
}
