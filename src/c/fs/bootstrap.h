#ifndef RAIDKON_UNIFIED_FS_BOOTSTRAP_H
#define RAIDKON_UNIFIED_FS_BOOTSTRAP_H

#include "php.h"

bool raidkon_unified_fs_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
);

bool raidkon_unified_fs_bootstrap_mount_registry(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
);

#endif
