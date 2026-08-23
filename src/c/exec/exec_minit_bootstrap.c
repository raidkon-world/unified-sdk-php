/*
 * MINIT: загрузка exec/polyfill inc-модулей из extension_dir с guard-проверками.
 *
 * Классы, уже зарегистрированные в C MINIT (enums, interfaces, …), пропускаются.
 * RINIT fallback — exec/bootstrap.c → raidkon_unified_exec_load_modules().
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "exec_modules.h"
#include "exec_minit_bootstrap.h"

#include <dlfcn.h>
#include <string.h>

static char raidkon_unified_exec_extension_dir[512];

static void raidkon_unified_exec_resolve_extension_dir(void)
{
	Dl_info info;
	const char *path;
	size_t len;
	char *slash;

	if (raidkon_unified_exec_extension_dir[0] != '\0') {
		return;
	}

	if (!dladdr((void *) raidkon_unified_exec_minit_bootstrap, &info) || !info.dli_fname) {
		return;
	}

	path = info.dli_fname;
	len = strlen(path);
	if (len >= sizeof(raidkon_unified_exec_extension_dir)) {
		len = sizeof(raidkon_unified_exec_extension_dir) - 1;
	}
	memcpy(raidkon_unified_exec_extension_dir, path, len);
	raidkon_unified_exec_extension_dir[len] = '\0';
	slash = strrchr(raidkon_unified_exec_extension_dir, '/');
	if (!slash) {
		slash = strrchr(raidkon_unified_exec_extension_dir, '\\');
	}
	if (slash) {
		slash[1] = '\0';
	}
}

void raidkon_unified_exec_minit_bootstrap(void)
{
	static const char *prefixes[3];
	static zend_bool prefixes_ready = 0;

	if (raidkon_unified_exec_is_loaded()) {
		return;
	}

	if (!prefixes_ready) {
		raidkon_unified_exec_resolve_extension_dir();
		prefixes[0] = raidkon_unified_exec_extension_dir[0] != '\0'
			? raidkon_unified_exec_extension_dir
			: NULL;
		prefixes[1] = "/usr/local/lib/php/extensions/no-debug-non-zts-20240924/";
		prefixes[2] = NULL;
		prefixes_ready = 1;
	}

	for (int p = 0; prefixes[p] != NULL; p++) {
		if (!prefixes[p][0]) {
			continue;
		}
		if (raidkon_unified_exec_load_modules(prefixes[p])) {
			return;
		}
		if (raidkon_unified_exec_is_loaded()) {
			return;
		}
	}
}
