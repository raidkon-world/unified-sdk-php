#ifndef FS_ORIG_HANDLERS_H
#define FS_ORIG_HANDLERS_H

#include "php.h"
#include "manifest.h"

extern zif_handler raidkon_unified_orig_stream_resolve_include_path;
extern zif_handler raidkon_unified_orig_chdir;
extern zif_handler raidkon_unified_orig_getcwd;

#define RAIDKON_OVERRIDE_ORIG_DECL(name) extern zif_handler raidkon_unified_orig_##name;
RAIDKON_UNIFIED_FILE_OVERRIDE_FUNCS(RAIDKON_OVERRIDE_ORIG_DECL)
#undef RAIDKON_OVERRIDE_ORIG_DECL

zif_handler raidkon_unified_orig_lookup(const char *internal);

bool raidkon_unified_orig_call(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

#endif
