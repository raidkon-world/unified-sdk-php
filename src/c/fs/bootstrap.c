/*
 * SPL bootstrap: layered PHP inc modules for raidkon_unified extension.
 *
 * Порядок MINIT (src/c/bootstrap.c): stream interfaces → fs → stream handlers → exec.
 *
 * 1. exceptions
 * 2. stream — raidkon_unified_stream_bootstrap_spl() (src/c/stream/bootstrap.c)
 * 3. fs core (interfaces, Path, iterators, …)
 * 4. polyfill SPL
 * 5. providers (ufsr — flat list)
 *
 * bootstrap.inc в C не используем: compile_module раскрывает require и даёт
 * двойное объявление классов/enums.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap_internal.h"
#include "native.h"

static bool raidkon_unified_fs_bootstrap_compile_list(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size,
	const char **modules
)
{
	for (int m = 0; modules[m] != NULL; m++) {
		snprintf(inc_path, inc_path_size, "%s%s", prefix, modules[m]);
		if (!raidkon_unified_bootstrap_compile_module(inc_path)) {
			return 0;
		}
		if (modules_loaded != NULL) {
			(*modules_loaded)++;
		}
		if (strcmp(modules[m], "fs/interfaces.inc") == 0) {
			raidkon_fs_native_attach_interfaces();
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
	static const char *layer_exceptions[] = {
		"exceptions/exceptions.inc",
		"exceptions/Rule.php",
		NULL,
	};

	static const char *layer_fs_core[] = {
		"fs/interfaces.inc",
		"fs/AliasRegistry.inc",
		"fs/FsRegistry.inc",
		"fs/iterators/FilteredIterator.inc",
		"fs/Entity.inc",
		"fs/EntityInfo.inc",
		"fs/PathInfo.inc",
		"fs/Path.inc",
		"fs/iterators/ListIterator.inc",
		"fs/iterators/EntitiesIterator.inc",
		"fs/Finder.inc",
		NULL,
	};

	static const char *layer_polyfill_spl[] = {
		"polyfill/fs/SplSupport.inc",
		"polyfill/fs/SplPathInfoTrait.inc",
		"polyfill/fs/SplIteratorBasenameTrait.inc",
		"polyfill/fs/SplIteratorEntryMetaTrait.inc",
		"polyfill/stream/EntityDirectoryStream.inc",
		"polyfill/fs/Directory.inc",
		"polyfill/fs/invoke.inc",
		"polyfill/fs/NativeIterator.inc",
		"polyfill/fs/dispatch.inc",
		"polyfill/fs/func.inc",
		"polyfill/fs/SplFileInfo.inc",
		"polyfill/fs/SplFileObject.inc",
		"polyfill/fs/DirectoryIterator.inc",
		"polyfill/fs/FilesystemIterator.inc",
		"polyfill/fs/RecursiveDirectoryIterator.inc",
		NULL,
	};

	static const char *layer_providers_ufsr[] = {
		"fs/provider/ufsr/Constants.inc",
		"fs/provider/ufsr/Wire.inc",
		"fs/provider/ufsr/Superblock.inc",
		"fs/provider/ufsr/ClustersBlock.inc",
		"fs/provider/ufsr/InternalPath.inc",
		"fs/provider/ufsr/PathHasher.inc",
		"fs/provider/ufsr/Image.inc",
		"fs/provider/ufsr/PageLayout.inc",
		"fs/provider/ufsr/ChildRecord.inc",
		"fs/provider/ufsr/DirectoryReader.inc",
		"fs/provider/ufsr/IndexBuckets.inc",
		"fs/provider/ufsr/IndexReader.inc",
		"fs/provider/ufsr/PathResolver.inc",
		"fs/provider/ufsr/PayloadReader.inc",
		"fs/provider/ufsr/ResolvedEntry.inc",
		"fs/provider/ufsr/FreeList.inc",
		"fs/provider/ufsr/DirectoryWriter.inc",
		"fs/provider/ufsr/IndexWriter.inc",
		"fs/provider/ufsr/PayloadWriter.inc",
		"fs/provider/ufsr/ImageMutator.inc",
		"fs/provider/ufsr/PackSession.inc",
		"fs/provider/ufsr/EntityInfo.inc",
		"fs/provider/ufsr/ContentStream.inc",
		"fs/provider/ufsr/ImagePacker.inc",
		"fs/provider/ufsr/UfsrFs.inc",
		NULL,
	};

	static const char **layers[] = {
		layer_exceptions,
		layer_fs_core,
		layer_polyfill_spl,
		layer_providers_ufsr,
		NULL,
	};

	for (int l = 0; layers[l] != NULL; l++) {
		if (!raidkon_unified_fs_bootstrap_compile_list(
			prefix, modules_loaded, inc_path, inc_path_size, layers[l])) {
			return 0;
		}
	}

	return 1;
}
