#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "exec_helpers.h"
#include "process_resource.h"
#include "../fs/api.h"
#include "../fs/mount_registry.h"
#include "../fs/ufsr/ufsr_internal.h"
#include "../raidkon_php_compat.h"
#include "../stream/stream_internal.h"
#include "ext/standard/php_filestat.h"

#include <string.h>
#include <stdio.h>
#include <time.h>

typedef void (*rcg_drain_deferred_php_shutdowns_fn)(void);
typedef void (*rcg_flush_selective_orphan_releases_fn)(void);

typedef int (*raidkon_php_bridge_eval_is_active_fn)(void);

static volatile sig_atomic_t raidkon_exec_ufsr_recover_pending = 0;

void raidkon_exec_diag(const char *event)
{
	const char *enabled = getenv("RCG_EMBED_PROC_DIAG");
	const char *worker_timing = getenv("RCG_EMBED_WORKER_TIMING");
	struct timespec now;

	if ((!enabled || strcmp(enabled, "1") != 0)
		&& (!worker_timing || strcmp(worker_timing, "1") != 0)) {
		return;
	}
	if (!event) {
		return;
	}
	clock_gettime(CLOCK_REALTIME, &now);
	if (dprintf(9, "[embed-c] ts=%lld.%09ld event=%s\n",
		(long long) now.tv_sec, now.tv_nsec, event) < 0) {
		dprintf(2, "[embed-c] ts=%lld.%09ld event=%s\n",
			(long long) now.tv_sec, now.tv_nsec, event);
	}
}

bool raidkon_exec_php_bridge_eval_is_active(void)
{
	static raidkon_php_bridge_eval_is_active_fn fn = NULL;
	static int resolved = 0;

	if (!resolved) {
		fn = (raidkon_php_bridge_eval_is_active_fn) dlsym(RTLD_DEFAULT, "php_bridge_eval_is_active");
		if (!fn) {
			fn = (raidkon_php_bridge_eval_is_active_fn) dlsym(RTLD_DEFAULT, "rcg_php_bridge_eval_is_active");
		}
		resolved = 1;
	}

	return fn != NULL && fn();
}

static void raidkon_exec_flush_selective_orphan_releases(void)
{
	static rcg_flush_selective_orphan_releases_fn fn = NULL;
	static int resolved = 0;

	if (!resolved) {
		fn = (rcg_flush_selective_orphan_releases_fn) dlsym(
			RTLD_DEFAULT,
			"rcg_flush_selective_orphan_releases"
		);
		resolved = 1;
	}
	if (fn != NULL) {
		fn();
	}
}

bool raidkon_exec_is_embed_host_env(void)
{
	const char *embed = getenv("EMBED_UFSR_PATH");

	return embed != NULL && embed[0] != '\0';
}

bool raidkon_exec_proc_open_cwd_is_virtual_mount(const zval *cwd)
{
	zval handler;
	const char *primary;
	size_t primary_len;
	size_t cwd_len;

	if (!cwd || Z_TYPE_P(cwd) != IS_STRING || Z_STRLEN_P(cwd) == 0) {
		return 0;
	}

	if (raidkon_mount_cwd_under_primary(cwd)) {
		return 1;
	}

	primary = raidkon_mount_registry_primary();
	if (primary) {
		primary_len = strlen(primary);
		cwd_len = Z_STRLEN_P(cwd);
		/* stub-ufsr: proc_open cwd may be /container while EMBED_MOUNT=/container/app. */
		if (cwd_len <= primary_len
			&& memcmp(primary, Z_STRVAL_P(cwd), cwd_len) == 0
			&& (cwd_len == primary_len || primary[cwd_len] == '/')
		) {
			return 1;
		}
	}

	raidkon_fs_handler_resolve_present(Z_STR_P(cwd), &handler);
	bool native = raidkon_fs_handler_is_native_zval(&handler);
	zval_ptr_dtor(&handler);

	return !native;
}

void raidkon_exec_drain_deferred_php_shutdowns(void)
{
	static rcg_drain_deferred_php_shutdowns_fn drain = NULL;
	static int resolved = 0;

	if (!raidkon_exec_is_embed_host_env() && !raidkon_exec_php_bridge_eval_is_active()) {
		return;
	}

	if (!resolved) {
		drain = (rcg_drain_deferred_php_shutdowns_fn) dlsym(RTLD_DEFAULT, "rcg_drain_deferred_php_shutdowns");
		resolved = 1;
	}

	if (drain != NULL) {
		raidkon_exec_diag("deferred-shutdown-drain-begin");
		drain();
		raidkon_exec_diag("deferred-shutdown-drain-end");
	}
}

void raidkon_unified_flush_deferred_process_resources(void)
{
	raidkon_exec_diag("deferred-process-resources-begin");
	raidkon_unified_process_resource_flush_deferred_handler_releases();

	if (!raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_unified_process_resource_flush_deferred_destroys();
	}
	raidkon_exec_diag("deferred-process-resources-end");
}

void raidkon_exec_request_ufsr_recover_after_embed_proc_epoch(void)
{
	int eval_active = raidkon_exec_php_bridge_eval_is_active();

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] ufsr_recover request eval_active=%d pending=%d\n",
			eval_active, (int) raidkon_exec_ufsr_recover_pending);
		fflush(stderr);
	}

	if (eval_active) {
		raidkon_exec_ufsr_recover_pending = 1;
		return;
	}
	raidkon_ufsr_recover_all_after_embed_proc_epoch_impl();
}

void raidkon_exec_drain_deferred_ufsr_recover(void)
{
	if (raidkon_exec_ufsr_recover_pending == 0) {
		return;
	}
	if (raidkon_exec_php_bridge_eval_is_active()) {
		return;
	}
	raidkon_exec_ufsr_recover_pending = 0;
	raidkon_ufsr_recover_all_after_embed_proc_epoch_impl();
	php_clear_stat_cache(1, NULL, 0);
}

void raidkon_exec_begin_embed_proc_epoch(void)
{
	/* During php_bridge_eval only reset stream_select; shutdown drain is post-eval. */
	if (raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_exec_reset_embed_epoch_state();
		return;
	}
	/* EpochBeforeProcOpen: drain deferred C+Go shutdown, then force_reset stream_select. */
	raidkon_exec_drain_deferred_php_shutdowns();
	raidkon_unified_flush_deferred_process_resources();
	raidkon_exec_reset_embed_epoch_state();
}

void raidkon_exec_end_embed_proc_epoch(bool flush_handler_releases)
{
	if (raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_exec_flush_selective_orphan_releases();
		raidkon_unified_stream_select_embed_force_reset();
		raidkon_exec_request_ufsr_recover_after_embed_proc_epoch();
		return;
	}

	if (flush_handler_releases) {
		raidkon_unified_process_resource_flush_deferred_handler_releases();
	}
	raidkon_exec_reset_embed_epoch_state();

	if (raidkon_exec_orphan_registry_is_empty()) {
		raidkon_exec_drain_deferred_php_shutdowns();
		raidkon_unified_flush_deferred_process_resources();
	}

	raidkon_exec_request_ufsr_recover_after_embed_proc_epoch();
	php_clear_stat_cache(1, NULL, 0);
}

void raidkon_exec_end_embed_request_epoch(void)
{
	if (!raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_exec_drain_deferred_php_shutdowns();
		raidkon_unified_flush_deferred_process_resources();
	}
	raidkon_exec_reset_embed_epoch_state();
}

void raidkon_exec_after_native_subprocess_close(void)
{
	if (raidkon_exec_php_bridge_eval_is_active()) {
		return;
	}
	raidkon_unified_flush_deferred_process_resources();
}

void raidkon_exec_reset_embed_epoch_state(void)
{
	static zend_class_entry *embed_executer_ce = NULL;
	zval ret;

	/* resetStreamSelectState* объявлены как void. Без ZVAL_UNDEF
	 * zend_call_known_function получает неинициализированный zval как место
	 * результата, а последующий zval_ptr_dtor(&ret) освобождает мусор —
	 * zend_mm_heap corrupted. Порча происходила на каждом proc_open не-PHP
	 * команды: begin_embed_proc_epoch → сюда. */
	ZVAL_UNDEF(&ret);

	raidkon_unified_stream_select_embed_force_reset();

	if (!embed_executer_ce) {
		embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	}

	if (!embed_executer_ce) {
		return;
	}

	{
		const char *reset_method = raidkon_exec_php_bridge_eval_is_active()
			? "resetStreamSelectStateAfterProcClose"
			: "resetStreamSelectState";

		if (raidkon_exec_call_static(embed_executer_ce, reset_method, NULL, 0, &ret) == SUCCESS) {
			zval_ptr_dtor(&ret);
		}
	}
}

zend_class_entry *raidkon_exec_lookup_class(const char *fqcn)
{
	zend_string *lcname = zend_string_tolower(zend_string_init(fqcn, strlen(fqcn), 0));
	zend_class_entry *ce = NULL;

	if (CG(class_table)) {
		ce = zend_hash_find_ptr(CG(class_table), lcname);
	}
	if (!ce && EG(class_table)) {
		ce = zend_hash_find_ptr(EG(class_table), lcname);
	}
	zend_string_release(lcname);

	return ce;
}

zend_result raidkon_exec_call_static(
	zend_class_entry *ce,
	const char *method,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	if (!ce) {
		return FAILURE;
	}

	zend_function *fn = zend_hash_str_find_ptr_lc(&ce->function_table, method, strlen(method));

	if (!fn) {
		fn = zend_hash_str_find_ptr(&ce->function_table, method, strlen(method));
	}

	if (!fn) {
		return FAILURE;
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
		&& (strcmp(method, "run") == 0 || strcmp(method, "dispatch") == 0)
	) {
		fprintf(stderr, "[embed] call_static %s fn=%p ce=%s arg0=%d arg1=%d\n",
			method, (void *) fn, ce->name->val, num_args > 0 ? (int) Z_TYPE(args[0]) : -1,
			num_args > 1 ? (int) Z_TYPE(args[1]) : -1);
	}

	zend_call_known_function(fn, NULL, ce, return_value, num_args, args, NULL);

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
		&& strcmp(method, "dispatch") == 0
	) {
		fprintf(stderr, "[embed] call_static dispatch returned ex=%d\n", EG(exception) ? 1 : 0);
	}

	return EG(exception) ? FAILURE : SUCCESS;
}

zend_function *raidkon_exec_lookup_method(zend_class_entry *ce, const char *method)
{
	zend_function *fn;

	if (!ce || !method) {
		return NULL;
	}

	fn = zend_hash_str_find_ptr_lc(&ce->function_table, method, strlen(method));
	if (!fn) {
		fn = zend_hash_str_find_ptr(&ce->function_table, method, strlen(method));
	}

	return fn;
}

zend_result raidkon_exec_call_user(const char *fqfn, zval *args, uint32_t num_args, zval *return_value)
{
	zval func;

	ZVAL_STRING(&func, fqfn);
	if (call_user_function(EG(function_table), NULL, &func, return_value, num_args, args) != SUCCESS) {
		zval_ptr_dtor(&func);
		return FAILURE;
	}
	zval_ptr_dtor(&func);

	return EG(exception) ? FAILURE : SUCCESS;
}

zend_object *raidkon_exec_enum_case(zend_class_entry *ce, const char *case_name)
{
	zend_string *name = zend_string_init(case_name, strlen(case_name), 0);
	zend_object *obj = NULL;

	obj = zend_enum_get_case(ce, name);
	zend_string_release(name);

	return obj;
}

zend_object *raidkon_exec_enum_case_long(zend_class_entry *ce, zend_long value)
{
	zend_object *obj = NULL;

	if (!ce) {
		return NULL;
	}

	if (zend_enum_get_case_by_value(&obj, ce, value, NULL, 0) != SUCCESS) {
		return NULL;
	}

	return obj;
}

void raidkon_exec_throw(const char *exception_fqcn, const char *message)
{
	zend_class_entry *ce = raidkon_exec_lookup_class(exception_fqcn);

	if (!ce) {
		ce = zend_ce_exception;
	}
	zend_throw_exception(ce, message, 0);
}

zend_class_entry *raidkon_exec_register_final_class(const char *fqcn, const zend_function_entry *methods)
{
	zend_class_entry ce;
	zend_class_entry *registered;

	INIT_CLASS_ENTRY(ce, fqcn, methods);
	registered = zend_register_internal_class_ex(&ce, NULL);
	registered->ce_flags |= ZEND_ACC_FINAL;

	return registered;
}

zend_class_entry *raidkon_exec_register_class(const char *fqcn, const zend_function_entry *methods)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, fqcn, methods);

	return zend_register_internal_class_ex(&ce, NULL);
}

void raidkon_exec_copy_property(zend_object *obj, const char *name, zval *value)
{
	zend_update_property(obj->ce, obj, name, strlen(name), value);
}

zval *raidkon_exec_read_property(zend_object *obj, const char *name)
{
	return zend_read_property(obj->ce, obj, name, strlen(name), 0, NULL);
}

zend_string *raidkon_exec_resolve_launcher_from_embed_ufsr(void)
{
	static const char *names[] = {"phpbin", "phpbin-standalone", NULL};
	const char *ufsr = getenv("EMBED_UFSR_PATH");
	char dir[4096];
	char buf[4096];
	struct stat st;
	size_t len;

	if (!ufsr || ufsr[0] == '\0') {
		return NULL;
	}

	snprintf(dir, sizeof(dir), "%s", ufsr);
	len = strlen(dir);
	while (len > 1 && dir[len - 1] != '/') {
		len--;
	}
	dir[len] = '\0';
	for (int level = 0; level < 4; level++) {
		for (int n = 0; names[n] != NULL; n++) {
			snprintf(buf, sizeof(buf), "%s/%s", dir, names[n]);
			if (stat(buf, &st) == 0 && S_ISREG(st.st_mode)
				&& (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0
			) {
				return zend_string_init(buf, strlen(buf), 0);
			}
		}

		len = strlen(dir);
		while (len > 1 && dir[len - 1] == '/') {
			dir[--len] = '\0';
		}
		while (len > 1 && dir[len - 1] != '/') {
			len--;
		}
		if (len <= 1) {
			break;
		}
		dir[len] = '\0';
	}

	return NULL;
}
