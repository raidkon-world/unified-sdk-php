#ifndef RAIDKON_UNIFIED_HTTP_BOOTSTRAP_H
#define RAIDKON_UNIFIED_HTTP_BOOTSTRAP_H

#include "php.h"

bool raidkon_unified_http_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
);

#endif
