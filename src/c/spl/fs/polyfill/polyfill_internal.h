#ifndef RAIDKON_UNIFIED_SPL_FS_POLYFILL_INTERNAL_H
#define RAIDKON_UNIFIED_SPL_FS_POLYFILL_INTERNAL_H

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "../common.h"
#include "../fs.h"

zend_class_entry *raidkon_polyfill_fs_lookup_class(const char *name);

zend_result raidkon_polyfill_fs_call_static(
	zend_class_entry *ce,
	const char *method,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

bool raidkon_polyfill_fs_spl_path(zend_string *path, zval *return_value);
bool raidkon_polyfill_fs_spl_dir_entries(zend_string *path, zval *return_value);
bool raidkon_polyfill_fs_entity_is_dir(zend_string *path);
bool raidkon_polyfill_fs_path_info(zend_string *path, zval *return_value);

void raidkon_polyfill_fs_throw_unexpected_value(const char *fmt, ...);

#endif
