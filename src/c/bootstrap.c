/*
 * RINIT orchestration: SPL bootstrap (fs + exec), aliases INI.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_compile.h"
#include "Zend/zend_execute.h"
#include "main/php_streams.h"
#include <dlfcn.h>
#include <string.h>
#include <unistd.h>

#include "extension.h"
#include "bootstrap.h"
#include "bootstrap_internal.h"
#include "fs/bootstrap.h"
#include "fs/fs_ini.h"
#include "exec/bootstrap.h"
#include "async/bootstrap.h"
#include "http/bootstrap.h"
#include "stream/stream.h"
#include "exec/exec_ini.h"

void raidkon_unified_exec_try_ini_auto_register_parsers(void);

static zend_bool raidkon_unified_spl_bootstrapped = 0;
static zend_bool raidkon_unified_spl_bootstrapping = 0;

bool raidkon_unified_file_spl_is_bootstrapping(void)
{
	return raidkon_unified_spl_bootstrapping;
}

bool raidkon_unified_bootstrap_spl_is_bootstrapped(void)
{
	return raidkon_unified_spl_bootstrapped;
}

void raidkon_unified_bootstrap_spl_set_bootstrapped(zend_bool value)
{
	raidkon_unified_spl_bootstrapped = value;
}

bool raidkon_unified_bootstrap_spl_is_bootstrapping_flag(void)
{
	return raidkon_unified_spl_bootstrapping;
}

void raidkon_unified_bootstrap_spl_set_bootstrapping(zend_bool value)
{
	raidkon_unified_spl_bootstrapping = value;
}

static zend_string *raidkon_unified_bootstrap_read_file(const char *path)
{
	php_stream *stream;
	zend_string *contents;

	stream = php_stream_open_wrapper(path, "rb", REPORT_ERRORS, NULL);
	if (!stream) {
		return NULL;
	}

	contents = php_stream_copy_to_mem(stream, PHP_STREAM_COPY_ALL, 0);
	php_stream_close(stream);

	return contents;
}

bool raidkon_unified_bootstrap_compile_module(const char *inc_path, int boot_index)
{
	zend_string *code;
	FILE *boot_fp;
	zend_file_handle file_handle;
	zend_op_array *op_array;
	zend_execute_data *orig_execute_data = EG(current_execute_data);
	char boot_path[80];

	snprintf(
		boot_path,
		sizeof(boot_path),
		"/tmp/raidkon_unified_boot_%d_%d.php",
		(int) getpid(),
		boot_index
	);

	code = raidkon_unified_bootstrap_read_file(inc_path);
	if (!code) {
		return 0;
	}
	boot_fp = fopen(boot_path, "wb");
	if (!boot_fp) {
		zend_string_release(code);
		return 0;
	}
	if (ZSTR_LEN(code) >= 5 && strncmp(ZSTR_VAL(code), "<?php", 5) == 0) {
		fwrite(ZSTR_VAL(code), 1, ZSTR_LEN(code), boot_fp);
	} else {
		fwrite("<?php\n", 1, 6, boot_fp);
		fwrite(ZSTR_VAL(code), 1, ZSTR_LEN(code), boot_fp);
	}
	fclose(boot_fp);
	zend_string_release(code);

	zend_stream_init_filename(&file_handle, boot_path);
	op_array = zend_compile_file(&file_handle, ZEND_INCLUDE);
	zend_destroy_file_handle(&file_handle);
	if (!op_array) {
		unlink(boot_path);
		return 0;
	}
	EG(current_execute_data) = NULL;
	zend_execute(op_array, NULL);
	EG(current_execute_data) = orig_execute_data;
	destroy_op_array(op_array);
	efree(op_array);
	unlink(boot_path);

	return 1;
}

static char raidkon_unified_extension_dir[512];

static void raidkon_unified_resolve_extension_dir(void)
{
	Dl_info info;
	const char *path;
	size_t len;
	char *slash;

	if (raidkon_unified_extension_dir[0] != '\0') {
		return;
	}

	if (!dladdr((void *) raidkon_unified_bootstrap_spl_classes, &info) || !info.dli_fname) {
		return;
	}

	path = info.dli_fname;
	len = strlen(path);
	if (len >= sizeof(raidkon_unified_extension_dir)) {
		len = sizeof(raidkon_unified_extension_dir) - 1;
	}
	memcpy(raidkon_unified_extension_dir, path, len);
	raidkon_unified_extension_dir[len] = '\0';
	slash = strrchr(raidkon_unified_extension_dir, '/');
	if (!slash) {
		slash = strrchr(raidkon_unified_extension_dir, '\\');
	}
	if (slash) {
		slash[1] = '\0';
	}
}

void raidkon_unified_bootstrap_spl_classes(void)
{
	static const char *prefixes[4];
	static zend_bool prefixes_ready = 0;
	char inc_path[512];
	int boot_index;

	if (raidkon_unified_spl_bootstrapped || raidkon_unified_spl_bootstrapping) {
		return;
	}

	if (!prefixes_ready) {
		raidkon_unified_resolve_extension_dir();
		prefixes[0] = raidkon_unified_extension_dir[0] != '\0'
			? raidkon_unified_extension_dir
			: NULL;
		prefixes[1] = "/usr/local/lib/php/extensions/no-debug-non-zts-20240924/";
		prefixes[2] = "/tmp/";
		prefixes[3] = NULL;
		prefixes_ready = 1;
	}

	if (zend_hash_str_exists(
			EG(class_table),
			"raidkon\\unified\\polyfill\\stream\\enums\\streamtype",
			sizeof("raidkon\\unified\\polyfill\\stream\\enums\\streamtype") - 1
		)
		|| zend_hash_str_exists(
			EG(class_table),
			"raidkon\\unified\\stream\\enums\\lockoperation",
			sizeof("raidkon\\unified\\stream\\enums\\lockoperation") - 1
		)) {
		raidkon_unified_spl_bootstrapped = 1;
		return;
	}

	if (zend_hash_str_exists(
		EG(class_table),
		"raidkon\\unified\\exec\\executeregistry",
		sizeof("raidkon\\unified\\exec\\executeregistry") - 1
	)) {
		raidkon_unified_spl_bootstrapped = 1;
		return;
	}

	raidkon_unified_spl_bootstrapping = 1;
	for (int p = 0; prefixes[p] != NULL; p++) {
		if (!prefixes[p][0]) {
			continue;
		}
		zend_bool ok = 1;
		zend_bool any_loaded = 0;

		boot_index = 0;
		if (!raidkon_unified_stream_bootstrap_spl_interfaces(prefixes[p], &boot_index, inc_path, sizeof(inc_path))) {
			ok = 0;
			if (boot_index > 0) {
				any_loaded = 1;
			}
		}
		if (ok && !raidkon_unified_async_bootstrap_spl(prefixes[p], &boot_index, inc_path, sizeof(inc_path))) {
			ok = 0;
			if (boot_index > 0) {
				any_loaded = 1;
			}
		}
		if (ok && !raidkon_unified_http_bootstrap_spl(prefixes[p], &boot_index, inc_path, sizeof(inc_path))) {
			ok = 0;
			if (boot_index > 0) {
				any_loaded = 1;
			}
		}
		if (ok && !raidkon_unified_fs_bootstrap_spl(prefixes[p], &boot_index, inc_path, sizeof(inc_path))) {
			ok = 0;
			if (boot_index > 0) {
				any_loaded = 1;
			}
		}
		if (ok && !raidkon_unified_stream_bootstrap_spl_handlers(prefixes[p], &boot_index, inc_path, sizeof(inc_path))) {
			ok = 0;
			if (boot_index > 0) {
				any_loaded = 1;
			}
		}
		if (ok && !raidkon_unified_exec_bootstrap_spl(prefixes[p], &boot_index, inc_path, sizeof(inc_path))) {
			ok = 0;
			any_loaded = 1;
		}
		if (ok) {
			raidkon_unified_spl_bootstrapping = 0;
			raidkon_unified_spl_bootstrapped = 1;
			return;
		}
		/* Частичная загрузка с этого prefix — не пробуем следующий (redeclare классов). */
		if (any_loaded) {
			raidkon_unified_spl_bootstrapping = 0;
			raidkon_unified_spl_bootstrapped = 1;
			return;
		}
	}
	raidkon_unified_spl_bootstrapping = 0;
}

bool raidkon_unified_bootstrap_symbol_exists(const char *lc_name, zend_bool is_function)
{
	size_t len;

	if (lc_name == NULL || lc_name[0] == '\0') {
		return 0;
	}

	len = strlen(lc_name);
	if (is_function) {
		return zend_hash_str_exists(EG(function_table), lc_name, len);
	}

	return zend_hash_str_exists(EG(class_table), lc_name, len);
}

void raidkon_unified_aliases_try_ini_bootstrap(void)
{
	zval func;
	zval ret;

	if (!raidkon_unified_ini_auto_bootstrap_enabled()) {
		return;
	}

	if (!zend_hash_str_exists(
		EG(function_table),
		"raidkon_unified_aliases_try_ini_bootstrap",
		sizeof("raidkon_unified_aliases_try_ini_bootstrap") - 1
	)) {
		return;
	}

	ZVAL_STRING(&func, "raidkon_unified_aliases_try_ini_bootstrap");
	if (call_user_function(EG(function_table), NULL, &func, &ret, 0, NULL) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
	zval_ptr_dtor(&func);
}

void raidkon_unified_exec_try_ini_auto_register_parsers(void)
{
	zval func;
	zval ret;

	if (!raidkon_unified_ini_exec_auto_registration_default_parser_enabled()) {
		return;
	}

	if (!zend_hash_str_exists(
		EG(function_table),
		"raidkon_unified_exec_try_ini_auto_register_parsers",
		sizeof("raidkon_unified_exec_try_ini_auto_register_parsers") - 1
	)) {
		return;
	}

	ZVAL_STRING(&func, "raidkon_unified_exec_try_ini_auto_register_parsers");
	if (call_user_function(EG(function_table), NULL, &func, &ret, 0, NULL) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
	zval_ptr_dtor(&func);
}

void raidkon_unified_bootstrap_rinit(void)
{
	raidkon_unified_bootstrap_spl_classes();
	raidkon_unified_aliases_try_ini_bootstrap();
	raidkon_unified_exec_try_ini_auto_register_parsers();
}

void raidkon_unified_embed_prepare(void)
{
	raidkon_unified_bootstrap_rinit();
}
