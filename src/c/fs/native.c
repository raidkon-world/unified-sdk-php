/*
 * Native FS handler — singleton raidkon\unified\fs\handler\native\Fs (C internal class).
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../bootstrap.h"
#include "native.h"

static zval raidkon_fs_native_handler;
static bool raidkon_fs_native_handler_ready = 0;

void raidkon_fs_native_minit(void)
{
	raidkon_fs_native_register_class_entries();
}

void raidkon_fs_native_mshutdown(void)
{
}

void raidkon_fs_native_rshutdown(void)
{
	if (raidkon_fs_native_handler_ready) {
		zval_ptr_dtor(&raidkon_fs_native_handler);
		raidkon_fs_native_handler_ready = 0;
	}
}

void raidkon_fs_native_handler_zval(zval *out)
{
	if (!out) {
		return;
	}

	raidkon_unified_bootstrap_spl_classes_unless_bootstrapping();

	if (!raidkon_native_fs_ce) {
		ZVAL_NULL(out);
		return;
	}

	if (raidkon_unified_file_spl_is_bootstrapping()) {
		ZVAL_NULL(out);
		return;
	}

	if (!raidkon_fs_native_handler_ready) {
		object_init_ex(&raidkon_fs_native_handler, raidkon_native_fs_ce);
		raidkon_fs_native_handler_ready = 1;
	}

	ZVAL_COPY(out, &raidkon_fs_native_handler);
}

bool raidkon_fs_handler_is_native_zval(const zval *handler)
{
	if (!handler || Z_TYPE_P(handler) != IS_OBJECT) {
		return 1;
	}

	if (!raidkon_native_fs_ce) {
		return 1;
	}

	return instanceof_function(Z_OBJCE_P(handler), raidkon_native_fs_ce);
}
