/*
 * raidkon_unified_file_* — forwarders к internal PHP filesystem functions.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/file.h"
#include "internal.h"
#include "manifest.h"

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_unified_file_variadic, 0, 0, 0)
ZEND_END_ARG_INFO()

static bool raidkon_unified_fs_path_zv_is_falsy(zval *zv)
{
	return Z_TYPE_P(zv) == IS_FALSE || Z_TYPE_P(zv) == IS_NULL;
}

static bool raidkon_unified_fs_returns_false_on_falsy_path(const char *internal)
{
	return strcmp(internal, "filemtime") == 0;
}

void raidkon_unified_file_forward_zend(INTERNAL_FUNCTION_PARAMETERS, const char *internal)
{
	uint32_t skip = 0;
	uint32_t num_args = ZEND_NUM_ARGS();

	if (raidkon_unified_fs_entry(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, &skip)) {
		return;
	}

	if (!raidkon_unified_fs_is_auxiliary(internal)) {
		if (raidkon_unified_fs_returns_false_on_falsy_path(internal) && num_args > skip) {
			zval *path_zv = ZEND_CALL_ARG(execute_data, skip + 1);

			if (raidkon_unified_fs_path_zv_is_falsy(path_zv)) {
				RETURN_FALSE;
			}
		}

		if (raidkon_unified_fs_invoke_from_execute(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal) == SUCCESS) {
			return;
		}
	}

	raidkon_unified_file_forward_native_fallback(INTERNAL_FUNCTION_PARAM_PASSTHRU, internal, skip);
}

#define RAIDKON_UNIFIED_FILE_FORWARD(name) \
	PHP_FUNCTION(raidkon_unified_file_##name) \
	{ \
		raidkon_unified_file_forward_zend(INTERNAL_FUNCTION_PARAM_PASSTHRU, #name); \
	}

RAIDKON_UNIFIED_FILE_IO_READ_FUNCS(RAIDKON_UNIFIED_FILE_FORWARD)
RAIDKON_UNIFIED_FILE_IO_WRITE_PATH_FUNCS(RAIDKON_UNIFIED_FILE_FORWARD)
RAIDKON_UNIFIED_FILE_IO_WRITE_STREAM_FUNCS(RAIDKON_UNIFIED_FILE_FORWARD)

#undef RAIDKON_UNIFIED_FILE_FORWARD

#define RAIDKON_UNIFIED_FE_FUNC(name) RAIDKON_UNIFIED_FS_FE(#name, zif_raidkon_unified_file_##name, arginfo_raidkon_unified_file_variadic)

static const zend_function_entry raidkon_unified_file_io_functions[] = {
	RAIDKON_UNIFIED_FILE_IO_READ_FUNCS(RAIDKON_UNIFIED_FE_FUNC)
	RAIDKON_UNIFIED_FILE_IO_WRITE_PATH_FUNCS(RAIDKON_UNIFIED_FE_FUNC)
	RAIDKON_UNIFIED_FILE_IO_WRITE_STREAM_FUNCS(RAIDKON_UNIFIED_FE_FUNC)
	ZEND_FE_END
};

void raidkon_unified_file_io_register_functions(void)
{
	/* polyfill\\fs\\* — inc/polyfill/fs/func.inc */
}
