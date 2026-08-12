/*
 * SPL-bootstrap подсистемы http: raidkon\unified\http\*.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "bootstrap.h"

bool raidkon_unified_http_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const char *modules[] = {
		"http/AbortSignal.php",
		"http/InitOptions.php",
		"http/Request.php",
		"http/Response.php",
		"polyfill/http/Transport.inc",
		"http/fetch.inc",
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
