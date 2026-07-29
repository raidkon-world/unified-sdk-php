#ifndef RAIDKON_UNIFIED_ASYNC_BOOTSTRAP_H
#define RAIDKON_UNIFIED_ASYNC_BOOTSTRAP_H

#include "php.h"

bool raidkon_unified_async_bootstrap_spl(
	const char *prefix,
	int *boot_index,
	char *inc_path,
	size_t inc_path_size
);

#endif
