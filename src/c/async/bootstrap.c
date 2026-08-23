/*
 * SPL-bootstrap подсистемы async: классы регистрируются в MINIT (src/c/async/).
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
	(void) prefix;
	(void) modules_loaded;
	(void) inc_path;
	(void) inc_path_size;

	return 1;
}
