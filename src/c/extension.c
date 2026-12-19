/*
 * raidkon_unified — унификация FS/SPL/exec (raidkon\unified\*) + service bridge (raidkon\unified\serviceBridge\*).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/info.h"

#include "extension.h"
#include "extension_globals.h"
#include "bootstrap.h"
#include "fs/fs.h"
#include "fs/ufsr/ufsr_internal.h"
#include "exec/exec.h"
#include "exec/exec_ini.h"
#include "exec/exec_helpers.h"
#include "stream/stream.h"
#include "http/http.h"
#include "async/async.h"
#include "service_bridge/service_bridge.h"
#include "service_bridge/socket_bridge_ini.h"
#include "spl/spl.h"
#include "spl/fs/polyfill/polyfill.h"
#include <stdlib.h>
#include <string.h>

ZEND_DECLARE_MODULE_GLOBALS(raidkon_unified)

static zend_bool raidkon_unified_should_defer_embed_bootstrap(void)
{
	const char *defer = getenv("RAIDKON_EMBED_DEFER_FS_HOOKS");

	return defer && defer[0] == '1' && defer[1] == '\0';
}

static PHP_GINIT_FUNCTION(raidkon_unified)
{
	raidkon_unified_fs_php_ini_ginit(raidkon_unified_globals);
	raidkon_unified_exec_php_ini_ginit(raidkon_unified_globals);
	raidkon_unified_socket_bridge_php_ini_ginit(raidkon_unified_globals);
}

ZEND_BEGIN_ARG_INFO(arginfo_raidkon_unified_none, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_version)
{
	RETURN_STRING(PHP_RAIDKON_UNIFIED_VERSION);
}

PHP_MINIT_FUNCTION(raidkon_unified)
{
	raidkon_unified_spl_minit();
	raidkon_unified_async_minit(module_number, type);
	raidkon_unified_http_minit();
	raidkon_unified_fs_minit(module_number, type);
	raidkon_unified_stream_minit(module_number, type);
	raidkon_unified_exec_minit(module_number, type);
	raidkon_ufsr_late_minit();
	raidkon_unified_spl_fs_polyfill_late_minit();
	/* invoke/dispatch/func: RINIT guarded bootstrap (fs/bootstrap.c) */
	/* exec inc bootstrap — RINIT fallback (exec/bootstrap.c); MINIT compile segfaults */
	raidkon_unified_service_bridge_minit(module_number, type);
	return SUCCESS;
}

PHP_MSHUTDOWN_FUNCTION(raidkon_unified)
{
	raidkon_exec_diag("raidkon-mshutdown-begin");
	raidkon_unified_service_bridge_mshutdown(module_number, type);
	raidkon_unified_stream_mshutdown(module_number, type);
	raidkon_unified_exec_mshutdown(module_number, type);
	raidkon_unified_fs_mshutdown(module_number, type);
	raidkon_unified_http_mshutdown();
	raidkon_unified_spl_mshutdown();
	raidkon_exec_diag("raidkon-mshutdown-end");
	return SUCCESS;
}

PHP_RINIT_FUNCTION(raidkon_unified)
{
	if (!raidkon_unified_should_defer_embed_bootstrap()) {
		raidkon_unified_bootstrap_rinit();
	}
	raidkon_unified_stream_rinit();
	raidkon_unified_service_bridge_rinit();
	raidkon_async_rinit();
	return SUCCESS;
}

PHP_RSHUTDOWN_FUNCTION(raidkon_unified)
{
	raidkon_exec_diag("raidkon-rshutdown-begin");
	/* HTTP снимает curl-поллер, пока event loop ещё жив. */
	raidkon_unified_http_rshutdown();
	raidkon_async_rshutdown();
	raidkon_unified_exec_rshutdown();
	raidkon_unified_service_bridge_rshutdown();
	raidkon_unified_stream_rshutdown();
	raidkon_unified_fs_rshutdown();
	raidkon_exec_diag("raidkon-rshutdown-end");
	return SUCCESS;
}

static zend_result raidkon_unified_post_deactivate(void)
{
	raidkon_unified_fs_post_deactivate();
	return SUCCESS;
}

PHP_MINFO_FUNCTION(raidkon_unified)
{
	php_info_print_table_start();
	php_info_print_table_header(2, "raidkon_unified", "enabled");
	php_info_print_table_row(2, "Version", PHP_RAIDKON_UNIFIED_VERSION);
	php_info_print_table_row(2, "Runtime", "raidkon\\unified\\polyfill\\fs\\*, polyfill\\exec\\*, serviceBridge\\*, async\\*");
	raidkon_unified_fs_php_ini_minfo();
	raidkon_unified_exec_php_ini_minfo();
	raidkon_unified_service_bridge_minfo();
	php_info_print_table_end();

	DISPLAY_INI_ENTRIES();
}

static const zend_function_entry raidkon_unified_functions[] = {
	ZEND_NS_NAMED_FE("raidkon\\unified", version, zif_raidkon_unified_version, arginfo_raidkon_unified_none)
	ZEND_FE_END
};

zend_module_entry raidkon_unified_module_entry = {
	STANDARD_MODULE_HEADER,
	PHP_RAIDKON_UNIFIED_EXTNAME,
	raidkon_unified_functions,
	PHP_MINIT(raidkon_unified),
	PHP_MSHUTDOWN(raidkon_unified),
	PHP_RINIT(raidkon_unified),
	PHP_RSHUTDOWN(raidkon_unified),
	PHP_MINFO(raidkon_unified),
	PHP_RAIDKON_UNIFIED_VERSION,
	PHP_MODULE_GLOBALS(raidkon_unified),
	PHP_GINIT(raidkon_unified),
	NULL,
	raidkon_unified_post_deactivate,
	STANDARD_MODULE_PROPERTIES_EX
};

#ifdef ZTS
ZEND_TSRMLS_CACHE_DEFINE()
#endif

#ifdef COMPILE_DL_RAIDKON_UNIFIED
ZEND_GET_MODULE(raidkon_unified)
#endif
