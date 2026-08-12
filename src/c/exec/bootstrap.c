/*
 * SPL-bootstrap подсистемы exec: последовательная компиляция PHP inc-модулей
 * (парсер команд, ExecuteRegistry, polyfill func) в рантайме расширения.
 *
 * Вызывается из raidkon_unified_bootstrap_spl() при RINIT; порядок modules[]
 * задаёт зависимости между классами (интерфейсы и enum'ы — до реализаций).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"

bool raidkon_unified_exec_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const char *modules[] = {
		"exec/ExecuteMode.inc",
		"exec/SchedulerPriority.inc",
		"exec/Option.inc",
		"exec/parser/RunType.inc",
		"exec/parser/ExecutePartType.inc",
		"exec/parser/ExecutePart.inc",
		"exec/parser/ExecuteOperator.inc",
		"exec/parser/ExecuteCombinate.inc",
		"exec/parser/CommandParser.inc",
		"exec/parser/ExecuteParser.inc",
		"exec/parser/ExecuteCommand.inc",
		"exec/interfaces/ParseCommandInterface.php",
		"exec/parser/php/ArgvParser.inc",
		"exec/parser/php/Command.inc",
		"exec/parser/php/ParserCommand.inc",
		"exec/parser/ParseCommandRegistry.inc",
		"exec/parser/CommandTree.inc",
		"exec/parser/ExecIniBootstrap.inc",
		"exec/ExecuteSpec.inc",
		"exec/ExecuteSpecCompiler.inc",
		"exec/ProcessState.inc",
		"exec/ProcessStatus.inc",
		"exec/ProcessIoDescriptor.inc",
		"exec/interfaces/ProcessHandleInterface.php",
		"exec/interfaces/ProcessPipesInterface.php",
		"exec/ProcessPipes.inc",
		"exec/interfaces/ExecuteProcessInterface.php",
		"exec/interfaces/ExecuteResponseInterface.php",
		"polyfill/exec/interfaces/BaseProcessInterface.inc",
		"polyfill/exec/interfaces/OrphanReleaseHookInterface.inc",
		"exec/ExecuteProcess.inc",
		"exec/ExecuteResponse.inc",
		"exec/ExecuteRegisterEvent.inc",
		"exec/ExecuteRegisterResult.inc",
		"exec/ExecuteRegisterDispatch.inc",
		"exec/interfaces/ExecuteInterfaceRegistry.php",
		"exec/ExecuteRegistry.inc",
		"polyfill/exec/Native.inc",
		"polyfill/exec/interfaces/NativeBackedProcInterface.php",
		"polyfill/exec/NativeProxy.inc",
		"exec/Execute.inc",
		"polyfill/exec/PopenRegistry.inc",
		"polyfill/exec/ProcPipeOrphanRegistry.inc",
		"polyfill/exec/toResource.inc",
		"polyfill/exec/func_internal.inc",
		"polyfill/exec/func.inc",
		NULL,
	};

	for (int m = 0; modules[m] != NULL; m++) {
		snprintf(inc_path, inc_path_size, "%s%s", prefix, modules[m]);
		if (!raidkon_unified_bootstrap_compile_module(inc_path)) {
			return 0;
		}
		if (modules_loaded != NULL) {
			(*modules_loaded)++;
		}
	}

	return 1;
}
