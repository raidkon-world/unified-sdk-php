#ifndef RAIDKON_UNIFIED_STREAM_INTERNAL_H
#define RAIDKON_UNIFIED_STREAM_INTERNAL_H

#include "php.h"

void raidkon_unified_stream_register_functions(int module_number);

void raidkon_unified_stream_override_minit(void);
void raidkon_unified_stream_override_rinit(void);
void raidkon_unified_stream_override_mshutdown(void);

zend_result raidkon_unified_stream_invoke_meta_forward_args(
	const char *internal,
	zval *args_array,
	zval *return_value
);

zif_handler raidkon_unified_stream_get_orig_handler(const char *internal);

zend_result raidkon_unified_stream_native_call(
	const char *internal,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

/* Reset embed stream_select depth/cache between proc_open epochs (PHPUnit). */
void raidkon_unified_stream_select_embed_force_reset(void);

#endif
