#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "bootstrap.h"
#include "php.h"
#include "../bootstrap_internal.h"

#include <stdio.h>
#include <string.h>

typedef struct {
	const char *path;
	const char *guard_lc;
	zend_bool is_function;
} raidkon_unified_fs_bootstrap_module;

static zend_bool raidkon_unified_fs_bootstrap_compile_list(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size,
	const raidkon_unified_fs_bootstrap_module *modules
)
{
	for (int m = 0; modules[m].path != NULL; m++) {
		const raidkon_unified_fs_bootstrap_module *module = &modules[m];

		if (
			module->guard_lc != NULL
			&& raidkon_unified_bootstrap_symbol_exists(module->guard_lc, module->is_function)
		) {
			continue;
		}

		if (snprintf(inc_path, inc_path_size, "%s/%s", prefix, modules[m].path) >= (int) inc_path_size) {
			zend_error(E_WARNING, "raidkon_unified: inc path too long: %s/%s", prefix, modules[m].path);
			return 0;
		}
		if (!raidkon_unified_bootstrap_compile_module(inc_path)) {
			return 0;
		}
		if (modules_loaded != NULL) {
			(*modules_loaded)++;
		}
	}
	return 1;
}

bool raidkon_unified_fs_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const raidkon_unified_fs_bootstrap_module layer_fs_core[] = {
		{"fs/interfaces.inc", "raidkon\\unified\\fs\\interfaces\\fsinterface", 0},
		{"fs/AliasRegistry.inc", "raidkon\\unified\\fs\\aliasregistry", 0},
		{"fs/FsRegistry.inc", "raidkon\\unified\\fs\\fsregistry", 0},
		{"fs/MountRegistry.inc", "raidkon\\unified\\fs\\mountregistry", 0},
		{"fs/iterators/FilteredIterator.inc", "raidkon\\unified\\fs\\iterators\\filterediterator", 0},
		{"fs/Entity.inc", "raidkon\\unified\\fs\\entity", 0},
		{"fs/EntityInfo.inc", "raidkon\\unified\\fs\\entityinfo", 0},
		{"fs/PathInfo.inc", "raidkon\\unified\\fs\\pathinfo", 0},
		{"fs/Path.inc", "raidkon\\unified\\fs\\path", 0},
		{"fs/iterators/ListIterator.inc", "raidkon\\unified\\fs\\iterators\\listiterator", 0},
		{"fs/iterators/EntitiesIterator.inc", "raidkon\\unified\\fs\\iterators\\entitiesiterator", 0},
		{"fs/Finder.inc", "raidkon\\unified\\fs\\finder", 0},
		{NULL, NULL, 0},
	};

	static const raidkon_unified_fs_bootstrap_module layer_polyfill_spl[] = {
		{"polyfill/fs/SplSupport.inc", "raidkon\\unified\\polyfill\\fs\\spl_path", 1},
		{"polyfill/stream/EntityDirectoryStream.inc", "raidkon\\unified\\polyfill\\stream\\entitydirectorystream", 0},
		{"polyfill/fs/invoke.inc", "raidkon\\unified\\polyfill\\fs\\invokemeta", 0},
		{"polyfill/fs/NativeIterator.inc", "raidkon\\unified\\polyfill\\fs\\nativeiterator", 0},
		{"polyfill/fs/dispatch.inc", "raidkon_unified_fs_invoke_start", 1},
		{"polyfill/fs/func.inc", "raidkon\\unified\\polyfill\\fs\\stat", 1},
		{"polyfill/fs/SplFileInfo.inc", "raidkon\\unified\\polyfill\\fs\\splfileinfo", 0},
		{"polyfill/fs/SplFileObject.inc", "raidkon\\unified\\polyfill\\fs\\splfileobject", 0},
		{"polyfill/fs/DirectoryIterator.inc", "raidkon\\unified\\polyfill\\fs\\directoryiterator", 0},
		{"polyfill/fs/FilesystemIterator.inc", "raidkon\\unified\\polyfill\\fs\\filesystemiterator", 0},
		{"polyfill/fs/RecursiveDirectoryIterator.inc", "raidkon\\unified\\polyfill\\fs\\recursivedirectoryiterator", 0},
		{"polyfill/fs/Directory.inc", "raidkon\\unified\\polyfill\\fs\\directory", 0},
		{NULL, NULL, 0},
	};

	if (!raidkon_unified_bootstrap_symbol_exists("raidkon\\unified\\fs\\interfaces\\fsinterface", 0)) {
		if (!raidkon_unified_fs_bootstrap_compile_list(
			prefix, modules_loaded, inc_path, inc_path_size, layer_fs_core)) {
			return 0;
		}
	} else if (!raidkon_unified_fs_bootstrap_mount_registry(prefix, modules_loaded, inc_path, inc_path_size)) {
		return 0;
	}

	if (!raidkon_unified_fs_bootstrap_compile_list(
		prefix, modules_loaded, inc_path, inc_path_size, layer_polyfill_spl)) {
		return 0;
	}

	return 1;
}

bool raidkon_unified_fs_bootstrap_mount_registry(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
)
{
	static const raidkon_unified_fs_bootstrap_module layer_mount_registry[] = {
		{"fs/MountRegistry.inc", "raidkon\\unified\\fs\\mountregistry", 0},
		{NULL, NULL, 0},
	};

	if (raidkon_unified_bootstrap_symbol_exists("raidkon\\unified\\fs\\mountregistry", 0)) {
		return 1;
	}

	return raidkon_unified_fs_bootstrap_compile_list(
		prefix, modules_loaded, inc_path, inc_path_size, layer_mount_registry);
}
