/*
 * RINIT fallback exec-подсистемы: guarded компиляция inc-модулей.
 *
 * Классы, зарегистрированные в C MINIT (exec_enums, exec_interfaces, …),
 * пропускаются через guard в exec_modules.c.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "exec_modules.h"

bool raidkon_unified_exec_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	size_t before;
	size_t after;

	(void) inc_path;
	(void) inc_path_size;

	if (prefix == NULL || prefix[0] == '\0') {
		return 0;
	}

	if (raidkon_unified_exec_is_loaded()) {
		return 1;
	}

	before = raidkon_unified_exec_module_count();
	if (!raidkon_unified_exec_load_modules(prefix)) {
		return 0;
	}
	after = raidkon_unified_exec_module_count();

	if (modules_loaded != NULL && after > before) {
		*modules_loaded += (int) (after - before);
	}

	return 1;
}
