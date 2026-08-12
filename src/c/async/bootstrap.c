/*
 * SPL-bootstrap подсистемы async: интерфейсы и контракты raidkon\unified\async.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "bootstrap.h"

bool raidkon_unified_async_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const char *modules[] = {
		"async/exceptions/AsyncException.php",
		"async/exceptions/TimeoutException.php",
		"async/exceptions/CallCancelledException.php",
		"async/interfaces/PromiseInterface.inc",
		"async/interfaces/CallPromiseInterface.inc",
		"async/PromiseSettledResult.inc",
		"polyfill/async/EventLoop.inc",
		"polyfill/async/Promise.inc",
		"polyfill/async/CallPromise.inc",
		"polyfill/async/await.inc",
		"polyfill/async/async.inc",
		"async/sleep.inc",
		"async/timeout.inc",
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
