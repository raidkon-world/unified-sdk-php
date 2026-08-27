#ifndef FS_INVOKE_META_H
#define FS_INVOKE_META_H

#include "php.h"

void raidkon_unified_fs_polyfill_builtin_minit(void);
void raidkon_unified_fs_polyfill_builtin_mshutdown(void);
void raidkon_unified_fs_polyfill_late_minit(void);

bool raidkon_unified_fs_entity_polyfill_ready(void);

bool raidkon_fs_invoke_native_pipeline(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

bool raidkon_fs_invoke_handler_glob(
	zval *args,
	uint32_t num_args,
	zval *return_value
);

bool raidkon_fs_invoke_meta_dispatch_c(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value,
	bool falsy_path_returns_false
);

zend_result raidkon_unified_fs_invoke_meta_forward_zval(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value,
	bool falsy_path_returns_false
);

#endif
