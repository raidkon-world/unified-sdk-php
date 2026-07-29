#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/info.h"
#include "../extension.h"
#include "service_bridge.h"
#include "internal.h"
#include "socket_bridge_ini.h"
#include "../async/async.h"

zval sb_events_gen_closure;
zend_bool sb_events_gen_ready = 0;
zval sb_loop_closure;
zend_bool sb_loop_ready = 0;

void raidkon_unified_service_bridge_minit(int module_number, int module_type)
{
	raidkon_unified_socket_bridge_php_ini(module_number, module_type);
	raidkon_unified_async_minit(module_number, module_type);
	raidkon_unified_service_bridge_register_classes(module_number);
}

void raidkon_unified_service_bridge_rinit(void)
{
	sb_wire_rinit();

	if (!sb_events_gen_ready) {
		const char *events_code =
			"$GLOBALS['__st_events_gen'] = function ($s) { "
			"  while (true) { "
			"    $e = __st_server_poll_internal($s, 200); "
			"    if ($e === false) { continue; } "
			"    yield $e; "
			"  } "
			"};";
		ZVAL_UNDEF(&sb_events_gen_closure);
		if (zend_eval_stringl(events_code, strlen(events_code), &sb_events_gen_closure, "service_bridge_gen") == SUCCESS
			&& Z_TYPE(sb_events_gen_closure) == IS_OBJECT) {
			sb_events_gen_ready = 1;
		}
	}

	if (!sb_loop_ready) {
		const char *loop_code =
			"$GLOBALS['__st_server_loop'] = function ($server, $ms) { "
			"  return \\raidkon\\unified\\polyfill\\async\\Promise::deferred(function ($resolve) use ($server, $ms) { "
			"    $deadline = $ms > 0 ? microtime(true) + $ms / 1000.0 : null; "
			"    while (true) { "
			"      if (__st_server_is_closed($server)) { $resolve(null); return; } "
			"      $pollMs = 200; "
			"      if ($deadline !== null) { "
			"        $remain = (int)(($deadline - microtime(true)) * 1000); "
			"        if ($remain <= 0) { $resolve(null); return; } "
			"        if ($pollMs > $remain) { $pollMs = $remain; } "
			"      } "
			"      $ev = __st_server_poll_internal($server, $pollMs); "
			"      if ($ev !== false) { __st_server_dispatch_event($server, $ev); } "
			"    } "
			"  }); "
			"};";
		ZVAL_UNDEF(&sb_loop_closure);
		if (zend_eval_stringl(loop_code, strlen(loop_code), &sb_loop_closure, "service_bridge_loop") == SUCCESS
			&& Z_TYPE(sb_loop_closure) == IS_OBJECT) {
			sb_loop_ready = 1;
		}
	}
}

void raidkon_unified_service_bridge_rshutdown(void)
{
	if (sb_events_gen_ready) {
		zval_ptr_dtor(&sb_events_gen_closure);
		ZVAL_UNDEF(&sb_events_gen_closure);
		sb_events_gen_ready = 0;
	}
	if (sb_loop_ready) {
		zval_ptr_dtor(&sb_loop_closure);
		ZVAL_UNDEF(&sb_loop_closure);
		sb_loop_ready = 0;
	}
	sb_wire_rshutdown();
}

void raidkon_unified_service_bridge_mshutdown(int module_number, int module_type)
{
	(void) module_number;
	(void) module_type;

	if (sb_events_gen_ready) {
		ZVAL_UNDEF(&sb_events_gen_closure);
		sb_events_gen_ready = 0;
	}
	if (sb_loop_ready) {
		ZVAL_UNDEF(&sb_loop_closure);
		sb_loop_ready = 0;
	}
	if (sb_client_pool) {
		zend_hash_destroy(sb_client_pool);
		pefree(sb_client_pool, 1);
		sb_client_pool = NULL;
	}
}

void raidkon_unified_service_bridge_minfo(void)
{
	php_info_print_table_start();
	php_info_print_table_header(2, "service_bridge", "enabled");
	php_info_print_table_end();
	raidkon_unified_socket_bridge_php_ini_minfo();
}
