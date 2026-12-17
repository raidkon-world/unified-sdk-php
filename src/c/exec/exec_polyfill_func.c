#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "ext/standard/php_string.h"
#include "exec_polyfill_func.h"
#include "exec_helpers.h"
#include "exec_models.h"
#include "exec_execute.h"
#include "exec_enums.h"
#include "exec_interfaces.h"
#include "exec_process.h"
#include "exec_internal.h"
#include "exec_polyfill_aux.h"
#include "process_resource.h"
#include "../spl/exceptions.h"
#include "../stream/stream_classes.h"
#include "../stream/stream_ops.h"
#include "../fs/api.h"
#include "../fs/mount_registry.h"
#include "../fs/ufsr/ufsr_internal.h"

#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>
#include <dlfcn.h>

extern zif_handler raidkon_unified_orig_proc_open;
extern zif_handler raidkon_unified_orig_popen;
extern zif_handler raidkon_unified_orig_exec;

static zend_class_entry *raidkon_exec_native_backed_proc_iface_ce;
static zend_class_entry *raidkon_exec_execute_response_iface_ce;

static void raidkon_exec_stream_to_resource(zval *stream, zval *return_value);

bool raidkon_exec_tokenize_command_string(zend_string *cmd, zval *argv_out);
static bool raidkon_exec_command_string_needs_shell(zend_string *cmd);

static zval *raidkon_exec_byref_out_param(zval *param)
{
	if (Z_TYPE_P(param) == IS_REFERENCE) {
		return Z_REFVAL_P(param);
	}

	return param;
}

static bool raidkon_exec_call_string_function(const char *name, zval *args, uint32_t argc, zval *retval)
{
	zval fname;
	zend_fcall_info fci;
	zend_fcall_info_cache fcc;

	ZVAL_STRING(&fname, name);
	if (zend_fcall_info_init(&fname, 0, &fci, &fcc, NULL, NULL) != SUCCESS) {
		zval_ptr_dtor(&fname);
		return 0;
	}
	zval_ptr_dtor(&fname);

	fci.param_count = argc;
	fci.params = args;
	fci.retval = retval;
	if (zend_call_function(&fci, &fcc) != SUCCESS || Z_TYPE_P(retval) == IS_UNDEF) {
		return 0;
	}

	return 1;
}

static zend_string *raidkon_exec_resolve_runner_launcher(void)
{
	const char *env;
	char buf[4096];
	struct stat st;

	env = getenv("RAIDKON_CODEGUARD_RUNNER_LAUNCHER");
	if (env && env[0] != '\0' && stat(env, &st) == 0 && S_ISREG(st.st_mode)) {
		return zend_string_init(env, strlen(env), 0);
	}

	env = getenv("RAIDKON_CODEGUARD_RUNNER_DIR");
	if (env && env[0] != '\0') {
		snprintf(buf, sizeof(buf), "%s/run.php", env);
		if (stat(buf, &st) == 0 && S_ISREG(st.st_mode)) {
			return zend_string_init(buf, strlen(buf), 0);
		}
	}

	{
		zval *dir_zv = zend_get_constant_str(
			"RAIDKON_CODEGUARD_RUNNER_DIR",
			sizeof("RAIDKON_CODEGUARD_RUNNER_DIR") - 1
		);

		if (dir_zv && Z_TYPE_P(dir_zv) == IS_STRING && Z_STRLEN_P(dir_zv) > 0) {
			snprintf(buf, sizeof(buf), "%s/run.php", Z_STRVAL_P(dir_zv));
			if (stat(buf, &st) == 0 && S_ISREG(st.st_mode)) {
				return zend_string_init(buf, strlen(buf), 0);
			}
		}
	}

	if (stat("/container/run.php", &st) == 0 && S_ISREG(st.st_mode)) {
		return zend_string_init("/container/run.php", sizeof("/container/run.php") - 1, 0);
	}

	snprintf(buf, sizeof(buf), "%s/run.php", raidkon_mount_registry_primary() ? raidkon_mount_registry_primary() : "");
	if (raidkon_mount_registry_primary() && stat(buf, &st) == 0 && S_ISREG(st.st_mode)) {
		return zend_string_init(buf, strlen(buf), 0);
	}

	/* stub-ufsr-prebin: no host-visible run.php; launcher is bundle phpbin. */
	{
		zend_string *embed_launcher = raidkon_exec_resolve_launcher_from_embed_ufsr();

		if (embed_launcher) {
			return embed_launcher;
		}
	}

	return NULL;
}

static zend_object *raidkon_exec_spec_from_argv(zval *argv)
{
	zval args[1], ret;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return NULL;
	}

	ZVAL_COPY(&args[0], argv);
	{
		zend_result call_ok = raidkon_exec_call_static(
			raidkon_unified_exec_spec_compiler_ce, "fromArgv", args, 1, &ret
		);

		if (call_ok != SUCCESS || Z_TYPE(ret) != IS_OBJECT) {
			if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
				zend_function *from_argv_fn = raidkon_unified_exec_spec_compiler_ce
					? zend_hash_str_find_ptr(
						&raidkon_unified_exec_spec_compiler_ce->function_table,
						"fromArgv", sizeof("fromArgv") - 1
					)
					: NULL;
				fprintf(stderr, "[embed] spec_from_argv fail call=%d type=%d ex=%d compiler=%p fromArgv=%p\n",
					call_ok == SUCCESS ? 1 : 0, (int) Z_TYPE(ret), EG(exception) ? 1 : 0,
					(void *) raidkon_unified_exec_spec_compiler_ce, (void *) from_argv_fn);
				if (EG(exception)) {
					zval msg, ex;
					ZVAL_OBJ(&ex, EG(exception));
					zend_call_known_function(
						zend_hash_str_find_ptr(&Z_OBJCE(ex)->function_table, "getMessage", sizeof("getMessage") - 1),
						Z_OBJ(ex), Z_OBJCE(ex), &msg, 0, NULL, NULL
					);
					if (Z_TYPE(msg) == IS_STRING) {
						fprintf(stderr, "[embed] spec_from_argv ex=%.*s\n",
							(int) Z_STRLEN(msg), Z_STRVAL(msg));
					}
					zval_ptr_dtor(&msg);
				}
			}
			zval_ptr_dtor(&args[0]);
			return NULL;
		}
	}
	zval_ptr_dtor(&args[0]);

	{
		zend_object *obj = Z_OBJ(ret);

		GC_ADDREF(obj);
		return obj;
	}
}

static bool raidkon_exec_launcher_is_embed_host(zend_string *launcher)
{
	size_t len;
	struct stat st;

	if (!launcher || ZSTR_LEN(launcher) == 0) {
		return 0;
	}
	len = ZSTR_LEN(launcher);
	if (len >= 4 && memcmp(ZSTR_VAL(launcher) + len - 4, ".php", 4) == 0) {
		return 0;
	}
	if (stat(ZSTR_VAL(launcher), &st) != 0 || !S_ISREG(st.st_mode)) {
		return 0;
	}

	return (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0;
}

static bool raidkon_exec_argv0_is_php_interpreter(zval *argv, zend_string *launcher)
{
	zval *arg0;
	zend_string *cmd;
	const char *base;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	arg0 = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
	if (!arg0 || Z_TYPE_P(arg0) != IS_STRING || Z_STRLEN_P(arg0) == 0) {
		return 0;
	}
	cmd = Z_STR_P(arg0);
	if (launcher && zend_string_equals(cmd, launcher)) {
		return 1;
	}
	base = strrchr(ZSTR_VAL(cmd), '/');
	base = base ? base + 1 : ZSTR_VAL(cmd);
	if (strcmp(base, "php") == 0 || strcmp(base, "phpbin") == 0) {
		return 1;
	}
	if (strncmp(base, "php", 3) == 0) {
		const char *ver = base + 3;

		if (*ver == '\0' || (*ver >= '0' && *ver <= '9')) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_collapse_embed_subprocess_argv(zval *argv, zend_string *launcher)
{
	zval new_argv, *extra;
	zend_ulong idx, start_idx = (zend_ulong) -1, new_idx = 0;
	zend_ulong num;

	if (!raidkon_exec_launcher_is_embed_host(launcher) || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}

	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 0; idx + 1 < num; idx++) {
		zval *z_launcher = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		zval *z_entry = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);

		if (z_launcher && Z_TYPE_P(z_launcher) == IS_STRING
			&& zend_string_equals(Z_STR_P(z_launcher), launcher)
			&& z_entry && Z_TYPE_P(z_entry) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(z_entry), "--subprocess-entry")
		) {
			start_idx = idx;
			break;
		}
	}
	if (start_idx == (zend_ulong) -1) {
		return 0;
	}

	array_init(&new_argv);
	ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(argv), idx, extra) {
		if (idx < start_idx) {
			continue;
		}
		{
			zval z_copy;

			if (idx == start_idx) {
				ZVAL_STR_COPY(&z_copy, launcher);
			} else {
				ZVAL_COPY(&z_copy, extra);
			}
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_argv_has_subprocess_entry(zval *argv)
{
	zend_ulong num, idx;
	zval *zv;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 0; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (zv && Z_TYPE_P(zv) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(zv), "--subprocess-entry")
		) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_rewrite_embed_subprocess_argv_for_native_spawn(zval *argv)
{
	zval *zv0;
	const char *standalone = "/usr/local/bin/phpbin-standalone";
	char buf[4096];
	struct stat st;
	const char *ufsr;
	size_t len;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY
		|| !raidkon_exec_is_embed_host_env()
		|| !raidkon_exec_argv_has_subprocess_entry(argv)
		|| !raidkon_exec_argv0_is_php_interpreter(argv, NULL)
	) {
		return 0;
	}

	if (stat(standalone, &st) != 0 || !S_ISREG(st.st_mode)
		|| (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0
	) {
		ufsr = getenv("EMBED_UFSR_PATH");
		if (!ufsr || ufsr[0] == '\0') {
			return 0;
		}
		snprintf(buf, sizeof(buf), "%s", ufsr);
		len = strlen(buf);
		while (len > 1 && buf[len - 1] != '/') {
			len--;
		}
		buf[len] = '\0';
		snprintf(buf + len, sizeof(buf) - len, "phpbin-standalone");
		standalone = buf;
		if (stat(standalone, &st) != 0 || !S_ISREG(st.st_mode)
			|| (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) == 0
		) {
			return 0;
		}
	}

	zv0 = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
	if (!zv0) {
		return 0;
	}
	zval_ptr_dtor(zv0);
	ZVAL_STRING(zv0, standalone);

	return 1;
}

static bool raidkon_exec_descriptor_spec_has_stdin_pipe(zval *descriptor_spec)
{
	zval *zv, *type_zv;

	if (!descriptor_spec || Z_TYPE_P(descriptor_spec) != IS_ARRAY) {
		return 0;
	}
	zv = zend_hash_index_find(Z_ARRVAL_P(descriptor_spec), 0);
	if (!zv || Z_TYPE_P(zv) != IS_ARRAY) {
		return 0;
	}
	type_zv = zend_hash_index_find(Z_ARRVAL_P(zv), 0);
	return type_zv && Z_TYPE_P(type_zv) == IS_STRING
		&& zend_string_equals_literal(Z_STR_P(type_zv), "pipe");
}

static void raidkon_exec_diag_proc_open_argv(const char *tag, zval *argv, zval *descriptor_spec)
{
	const char *diag = getenv("RCG_EMBED_PROC_DIAG");

	if (!diag || strcmp(diag, "1") != 0) {
		return;
	}

	fprintf(stderr, "[embed] proc_open %s stdin_pipe=%d",
		tag, raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec));
	if (argv && Z_TYPE_P(argv) == IS_ARRAY) {
		zend_ulong num = zend_hash_num_elements(Z_ARRVAL_P(argv));
		zend_ulong idx;

		for (idx = 0; idx < num; idx++) {
			zval *zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);

			if (zv && Z_TYPE_P(zv) == IS_STRING) {
				fprintf(stderr, " [%lu]=%.*s",
					(unsigned long) idx, (int) Z_STRLEN_P(zv), Z_STRVAL_P(zv));
			}
		}
	}
	fprintf(stderr, "\n");
}

static bool raidkon_exec_argv_has_stdin_job_file(zval *argv)
{
	zend_ulong num, idx;
	zval *zv;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING || Z_STRLEN_P(zv) < 2) {
			continue;
		}
		if (Z_STRVAL_P(zv)[0] == '/' && strstr(Z_STRVAL_P(zv), "/tmp/") != NULL) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_argv_is_stdin_subprocess_entry(zval *argv)
{
	zend_ulong num, idx;
	zval *zv;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 0; idx + 1 < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING
			|| !zend_string_equals_literal(Z_STR_P(zv), "--subprocess-entry")
		) {
			continue;
		}
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);

		return zv && Z_TYPE_P(zv) == IS_STRING
			&& Z_STRLEN_P(zv) == 1 && Z_STRVAL_P(zv)[0] == '-';
	}

	return 0;
}

static void raidkon_exec_mark_stdin_bridge_env(zval *env)
{
	if (env && Z_TYPE_P(env) == IS_ARRAY) {
		add_assoc_string(env, "RCG_EMBED_STDIN_BRIDGE", "1");
	}
	setenv("RCG_EMBED_STDIN_BRIDGE", "1", 1);
}

static bool raidkon_exec_is_embed_host(void)
{
	const char *embed = getenv("EMBED_UFSR_PATH");

	return embed && embed[0] != '\0';
}

void raidkon_exec_deliver_deferred_embed_command_starts(void)
{
	static zend_class_entry *embed_executer_ce = NULL;
	zval ret;

	if (!raidkon_exec_is_embed_host()) {
		return;
	}

	if (!embed_executer_ce) {
		embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	}

	if (!embed_executer_ce) {
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] deliverDeferred: EmbedExecuter class not found\n");
			fflush(stderr);
		}
		return;
	}

	if (raidkon_exec_call_static(embed_executer_ce, "deliverDeferredOnPipeIo", NULL, 0, &ret) != SUCCESS) {
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] deliverDeferred: call failed ex=%d\n", EG(exception) ? 1 : 0);
			fflush(stderr);
		}
		return;
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] deliverDeferred: done ex=%d\n", EG(exception) ? 1 : 0);
		fflush(stderr);
	}

	zval_ptr_dtor(&ret);

	/* Nested EmbedRunner eval can desync UFSR index/clusters on the embed host. */
	raidkon_exec_request_ufsr_recover_after_embed_proc_epoch();
}

void raidkon_exec_flush_pending_stream_select_stdin(void)
{
	static zend_class_entry *embed_executer_ce = NULL;
	zval ret;

	if (!raidkon_exec_is_embed_host()) {
		return;
	}

	if (!embed_executer_ce) {
		embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	}
	if (!embed_executer_ce) {
		return;
	}

	if (raidkon_exec_call_static(embed_executer_ce, "flushPendingStreamSelectStdin", NULL, 0, &ret) != SUCCESS) {
		return;
	}

	zval_ptr_dtor(&ret);
}

/* Go-хост phpbin экспортирует мост. Статический phpbin-static его не содержит:
 * polyfill proc_open тогда ждёт EmbedExecuter и зависает на pipe. */
static bool raidkon_exec_go_embed_bridge_present(void)
{
	static int resolved = 0;
	static bool present = 0;

	if (!resolved) {
		present = dlsym(RTLD_DEFAULT, "php_bridge_eval_is_active") != NULL
			|| dlsym(RTLD_DEFAULT, "rcg_php_bridge_eval_is_active") != NULL;
		resolved = 1;
	}

	return present;
}

static bool raidkon_exec_proc_open_should_use_polyfill(zval *cwd)
{
	if (raidkon_exec_is_embed_host()) {
		return raidkon_exec_go_embed_bridge_present();
	}
	if (!cwd || Z_TYPE_P(cwd) != IS_STRING || Z_STRLEN_P(cwd) == 0) {
		return 0;
	}

	{
		zval handler;
		bool native;

		raidkon_fs_handler_resolve_present(Z_STR_P(cwd), &handler);
		native = raidkon_fs_handler_is_native_zval(&handler);
		zval_ptr_dtor(&handler);

		return !native;
	}
}

static bool raidkon_exec_argv_uses_stdin_runner_script(zval *argv);

static bool raidkon_exec_embed_host_blocks_unrewritten_native(zval *argv)
{
	zend_string *launcher;
	zval *arg0;
	bool block;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY || raidkon_exec_argv_has_subprocess_entry(argv)) {
		return 0;
	}
	launcher = raidkon_exec_resolve_runner_launcher();
	if (!launcher || !raidkon_exec_launcher_is_embed_host(launcher)) {
		if (launcher) {
			zend_string_release(launcher);
		}
		return 0;
	}
	block = 1;
	arg0 = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
	if (arg0 && Z_TYPE_P(arg0) == IS_STRING && zend_string_equals(Z_STR_P(arg0), launcher)) {
		if (raidkon_exec_argv_uses_stdin_runner_script(argv)
			|| raidkon_exec_argv_has_subprocess_entry(argv)
		) {
			block = 0;
		}
	}
	zend_string_release(launcher);

	return block;
}

static bool raidkon_exec_rewrite_php_noscript_stdin_proc_argv(zval *argv, zend_string *launcher);

static bool raidkon_exec_try_embed_noscript_stdin_rewrite(zval *argv)
{
	zend_string *launcher;
	bool rewritten;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	launcher = raidkon_exec_resolve_runner_launcher();
	if (!launcher || !raidkon_exec_launcher_is_embed_host(launcher)) {
		if (launcher) {
			zend_string_release(launcher);
		}
		return 0;
	}
	rewritten = raidkon_exec_rewrite_php_noscript_stdin_proc_argv(argv, launcher);
	zend_string_release(launcher);

	return rewritten;
}

static void raidkon_exec_append_env_from_os(zval *env, const char *key)
{
	const char *value = getenv(key);

	if (value && value[0] != '\0') {
		add_assoc_string(env, key, value);
	}
}

static void raidkon_exec_mount_subprocess_env(zval *env_in, zval *env_out)
{
	static const char *keys[] = {
		"PATH", "HOME", "TMPDIR", "LANG", "LC_ALL",
		"RAIDKON_CODEGUARD_RUNNER_LAUNCHER", "RAIDKON_CODEGUARD_RUNNER_DIR",
		"EMBED_UFSR_PATH", "EMBED_MOUNT",
		"PHP_CRYPT_ROOT", "PHP_CRYPT_TESTS_DIR", "PHP_CRYPT_WORKSPACE",
		"PHP_INI_SCAN_DIR", "LD_LIBRARY_PATH",
		"RCG_EMBED_PROC_DIAG", "RCG_EMBED_PROC_TIMING",
		"RCG_EMBED_STDIN_BRIDGE",
		NULL,
	};

	array_init(env_out);
	for (int i = 0; keys[i] != NULL; i++) {
		raidkon_exec_append_env_from_os(env_out, keys[i]);
	}

	if (env_in && Z_TYPE_P(env_in) == IS_ARRAY) {
		zend_string *key;
		zval *val;

		ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(env_in), key, val) {
			if (key && val) {
				if (ZSTR_LEN(key) == sizeof("RAIDKON_UFSR_WORK_FILE") - 1
					&& memcmp(ZSTR_VAL(key), "RAIDKON_UFSR_WORK_FILE", sizeof("RAIDKON_UFSR_WORK_FILE") - 1) == 0
				) {
					continue;
				}
				zval z_copy;
				ZVAL_COPY(&z_copy, val);
				zend_hash_update(Z_ARRVAL_P(env_out), key, &z_copy);
			}
		} ZEND_HASH_FOREACH_END();
	}
}

static void raidkon_exec_promote_mounted_env(
	zval *env_buf,
	zval *effective_env,
	zval *proc_open_mounted_env,
	bool *proc_open_mounted_env_active,
	zval **env
)
{
	if (effective_env != env_buf) {
		return;
	}
	if (*proc_open_mounted_env_active) {
		zval_ptr_dtor(proc_open_mounted_env);
	}
	ZVAL_COPY(proc_open_mounted_env, env_buf);
	*proc_open_mounted_env_active = 1;
	*env = proc_open_mounted_env;
	zval_ptr_dtor(env_buf);
}

static bool raidkon_exec_rewrite_launcher_proc_argv(zval *argv, zend_string *launcher)
{
	zval *script_zv, *entry_zv, new_argv, *extra;
	zend_ulong idx;

	if (!launcher || ZSTR_LEN(launcher) == 0) {
		return 0;
	}

	script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), 1);
	if (!script_zv || Z_TYPE_P(script_zv) != IS_STRING
		|| !zend_string_equals(Z_STR_P(script_zv), launcher)
	) {
		return 0;
	}

	entry_zv = zend_hash_index_find(Z_ARRVAL_P(argv), 2);
	if (entry_zv && Z_TYPE_P(entry_zv) == IS_STRING
		&& zend_string_equals_literal(Z_STR_P(entry_zv), "--subprocess-entry")
	) {
		/* [PHP_BINARY, launcher, --subprocess-entry, ...] — only strip PHP_BINARY. */
		return raidkon_exec_collapse_embed_subprocess_argv(argv, launcher);
	}

	array_init(&new_argv);
	ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(argv), idx, extra) {
		zval z_copy;
		if (idx == 2) {
			zval z_entry;
			ZVAL_STRING(&z_entry, "--subprocess-entry");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), 2, &z_entry);
		}
		ZVAL_COPY(&z_copy, extra);
		zend_hash_index_add_new(
			Z_ARRVAL(new_argv),
			(zend_long) (idx >= 2 ? idx + 1 : idx),
			&z_copy
		);
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_rewrite_php_stdin_proc_argv(zval *argv, zend_string *launcher)
{
	zval new_argv, z_launcher, z_entry, z_stdin, z_copy;
	zend_ulong idx, new_idx = 0;
	zend_ulong stdin_idx = (zend_ulong) -1;
	zend_ulong num;
	zval *zv;

	if (!launcher || ZSTR_LEN(launcher) == 0 || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	if (!raidkon_exec_argv0_is_php_interpreter(argv, launcher)) {
		return 0;
	}

	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (zv && Z_TYPE_P(zv) == IS_STRING && zend_string_equals_literal(Z_STR_P(zv), "-")) {
			stdin_idx = idx;
			break;
		}
	}
	if (stdin_idx == (zend_ulong) -1) {
		return 0;
	}
	if (stdin_idx >= 2) {
		zval *prev = zend_hash_index_find(Z_ARRVAL_P(argv), stdin_idx - 1);

		if (prev && Z_TYPE_P(prev) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(prev), "--subprocess-entry")
		) {
			return 0;
		}
	}

	array_init(&new_argv);
	ZVAL_STR_COPY(&z_launcher, launcher);
	ZVAL_STRING(&z_entry, "--subprocess-entry");
	ZVAL_STRING(&z_stdin, "-");
	if (raidkon_exec_launcher_is_embed_host(launcher)) {
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_stdin);
		for (idx = 1; idx < num; idx++) {
			if (idx == stdin_idx) {
				continue;
			}
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
	} else {
		for (idx = 0; idx < num; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			if (idx == stdin_idx) {
				zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
				zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
				zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_stdin);
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
	}
	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_arg_is_script_path(zval *zv)
{
	size_t len;

	if (!zv || Z_TYPE_P(zv) != IS_STRING || Z_STRLEN_P(zv) == 0) {
		return 0;
	}
	if (Z_STRVAL_P(zv)[0] == '-') {
		return 0;
	}
	if (memchr(Z_STRVAL_P(zv), '=', Z_STRLEN_P(zv)) != NULL) {
		return 0;
	}
	if (Z_STRVAL_P(zv)[0] == '/') {
		return 1;
	}
	len = Z_STRLEN_P(zv);

	return len > 4 && memcmp(Z_STRVAL_P(zv) + len - 4, ".php", 4) == 0;
}

static bool raidkon_exec_path_under_mount(zend_string *path)
{
	return raidkon_mount_path_under_primary(path);
}

static bool raidkon_exec_zv_is_phpunit_temp_job_basename(zend_string *path)
{
	const char *base;
	size_t i;

	if (!path || ZSTR_LEN(path) == 0 || ZSTR_VAL(path)[0] != '/') {
		return 0;
	}
	base = strrchr(ZSTR_VAL(path), '/');
	base = base ? base + 1 : ZSTR_VAL(path);
	if (strlen(base) < 7) {
		return 0;
	}
	for (i = 0; i < 7; i++) {
		char c = base[i];

		if (c >= 'A' && c <= 'Z') {
			c += ('a' - 'A');
		}
		if ("phpunit"[i] != c) {
			return 0;
		}
	}

	return 1;
}

static bool raidkon_exec_zv_is_native_subprocess_job_path(zval *zv)
{
	if (!zv || Z_TYPE_P(zv) != IS_STRING || Z_STRLEN_P(zv) == 0) {
		return 0;
	}
	if (Z_STRVAL_P(zv)[0] != '/') {
		return 0;
	}
	if (raidkon_exec_zv_is_phpunit_temp_job_basename(Z_STR_P(zv))) {
		return 1;
	}

	return !raidkon_exec_path_under_mount(Z_STR_P(zv));
}

static bool raidkon_exec_argv_has_native_subprocess_job_target(zval *argv)
{
	zend_ulong num, idx;
	zval *zv;
	bool has_native = 0;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING) {
			continue;
		}
		if (zend_string_equals_literal(Z_STR_P(zv), "--")) {
			break;
		}
		if (Z_STRLEN_P(zv) == 2 && Z_STRVAL_P(zv)[0] == '-'
			&& Z_STRVAL_P(zv)[1] == 'f'
		) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);
			if (raidkon_exec_zv_is_native_subprocess_job_path(zv)) {
				has_native = 1;
			}
			continue;
		}
		if (raidkon_exec_zv_is_native_subprocess_job_path(zv)) {
			has_native = 1;
		}
	}

	return has_native;
}

static zend_string *raidkon_exec_command_string_strip_trailing_redirect(zend_string *cmd)
{
	size_t end = ZSTR_LEN(cmd);
	const char *suffix = "2>&1";
	size_t suffix_len = 4;

	while (end > 0 && (ZSTR_VAL(cmd)[end - 1] == ' ' || ZSTR_VAL(cmd)[end - 1] == '\t')) {
		end--;
	}
	if (end < suffix_len) {
		return NULL;
	}
	if (memcmp(ZSTR_VAL(cmd) + end - suffix_len, suffix, suffix_len) != 0) {
		return NULL;
	}
	end -= suffix_len;
	while (end > 0 && (ZSTR_VAL(cmd)[end - 1] == ' ' || ZSTR_VAL(cmd)[end - 1] == '\t')) {
		end--;
	}
	if (end == 0) {
		return NULL;
	}

	return zend_string_init(ZSTR_VAL(cmd), end, 0);
}

bool raidkon_exec_tokenize_proc_command_string(zend_string *cmd, zval *argv_out)
{
	zend_string *stripped = raidkon_exec_command_string_strip_trailing_redirect(cmd);
	zend_string *work = stripped ? stripped : cmd;
	bool ok = 0;

	if (!raidkon_exec_command_string_needs_shell(work)
		&& raidkon_exec_tokenize_command_string(work, argv_out)
	) {
		ok = 1;
	}
	if (stripped) {
		zend_string_release(stripped);
	}

	return ok;
}

static bool raidkon_exec_argv_has_execute_target(zval *argv)
{
	zend_ulong num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	zend_ulong idx;
	zval *zv;

	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING) {
			continue;
		}
		if (zend_string_equals_literal(Z_STR_P(zv), "--")) {
			break;
		}
		if (Z_STRLEN_P(zv) == 2 && Z_STRVAL_P(zv)[0] == '-' && Z_STRVAL_P(zv)[1] == 'f') {
			return 1;
		}
		if (zend_string_equals_literal(Z_STR_P(zv), "-")) {
			return 1;
		}
		if (zend_string_equals_literal(Z_STR_P(zv), "--subprocess-entry")) {
			return 1;
		}
		if (raidkon_exec_arg_is_script_path(zv)) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_argv_has_d_ini_value(zval *argv, const char *name)
{
	zend_ulong num, idx;
	zval *zv;
	size_t name_len;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY || name == NULL || name[0] == '\0') {
		return 0;
	}
	name_len = strlen(name);
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx + 1 < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING
			|| Z_STRLEN_P(zv) != 2
			|| Z_STRVAL_P(zv)[0] != '-'
			|| Z_STRVAL_P(zv)[1] != 'd'
		) {
			continue;
		}
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);
		if (!zv || Z_TYPE_P(zv) != IS_STRING || Z_STRLEN_P(zv) <= name_len) {
			continue;
		}
		if (memcmp(Z_STRVAL_P(zv), name, name_len) == 0 && Z_STRVAL_P(zv)[name_len] == '=') {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_argv_index_is_d_ini_name(zval *argv, zend_ulong idx, const char *name)
{
	zval *flag, *val;
	size_t name_len;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY || name == NULL || name[0] == '\0') {
		return 0;
	}
	flag = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
	if (!flag || Z_TYPE_P(flag) != IS_STRING
		|| Z_STRLEN_P(flag) != 2
		|| Z_STRVAL_P(flag)[0] != '-'
		|| Z_STRVAL_P(flag)[1] != 'd'
	) {
		return 0;
	}
	val = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);
	if (!val || Z_TYPE_P(val) != IS_STRING) {
		return 0;
	}
	name_len = strlen(name);
	if (Z_STRLEN_P(val) <= name_len) {
		return 0;
	}

	return memcmp(Z_STRVAL_P(val), name, name_len) == 0 && Z_STRVAL_P(val)[name_len] == '=';
}

static bool raidkon_exec_host_has_virtual_fs_mount(void)
{
	zval handler;
	zend_string *mount;
	bool virtual_mount = 0;
	const char *primary = raidkon_mount_registry_primary();

	if (!primary) {
		return 0;
	}

	mount = zend_string_init(primary, strlen(primary), 0);
	raidkon_fs_handler_resolve_present(mount, &handler);
	if (Z_TYPE(handler) != IS_UNDEF) {
		virtual_mount = !raidkon_fs_handler_is_native_zval(&handler);
		zval_ptr_dtor(&handler);
	}
	zend_string_release(mount);

	return virtual_mount;
}

static bool raidkon_exec_argv_has_short_flag(zval *argv, char flag)
{
	zend_ulong num, idx;
	zval *zv;
	char buf[3] = {'-', flag, '\0'};

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (zv && Z_TYPE_P(zv) == IS_STRING && Z_STRLEN_P(zv) == 2
			&& memcmp(Z_STRVAL_P(zv), buf, 2) == 0
		) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_argv_has_post_script_user_args(zval *argv)
{
	zend_ulong num, idx;
	zval *zv;
	bool seen_script = 0;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING) {
			continue;
		}
		if (zend_string_equals_literal(Z_STR_P(zv), "--")) {
			return idx + 1 < num;
		}
		if (Z_STRLEN_P(zv) == 2 && Z_STRVAL_P(zv)[0] == '-' && Z_STRVAL_P(zv)[1] == 'f') {
			if (idx + 1 >= num) {
				continue;
			}
			idx++;
			seen_script = 1;
			if (idx + 1 < num) {
				return 1;
			}
			continue;
		}
		if (Z_STRLEN_P(zv) == 2 && Z_STRVAL_P(zv)[0] == '-' && Z_STRVAL_P(zv)[1] == 'd') {
			if (idx + 1 < num) {
				idx++;
			}
			continue;
		}
		if (Z_STRVAL_P(zv)[0] == '-') {
			continue;
		}
		if (!seen_script && raidkon_exec_arg_is_script_path(zv)) {
			seen_script = 1;
			if (idx + 1 < num) {
				return 1;
			}
			continue;
		}
		if (seen_script) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_exec_rewrite_quiet_stdin_to_runner_script(zval *argv)
{
	zend_string *launcher;
	const char *dir;
	size_t dir_len;
	char runner_path[4096];
	struct stat st;
	zval new_argv, z_f, z_runner, z_copy;
	zend_ulong idx, new_idx = 0;
	zend_ulong num;
	zval *zv;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	/* Embed host routes quiet stdin via EmbedExecuter (--subprocess-entry -), not stdin-runner. */
	if (raidkon_exec_is_embed_host()) {
		return 0;
	}
	if (raidkon_exec_argv_has_post_script_user_args(argv)) {
		return 0;
	}
	/* PHPUnit @runInSeparateProcess writes the job to a temp file; route via
	 * --subprocess-entry in rewrite_php_external_script_proc_argv, not stdin runner. */
	if (raidkon_exec_argv_has_native_subprocess_job_target(argv)) {
		return 0;
	}
	if (raidkon_exec_argv_has_execute_target(argv)) {
		return 0;
	}
	if (!raidkon_exec_argv0_is_php_interpreter(argv, NULL)) {
		return 0;
	}
	launcher = raidkon_exec_resolve_runner_launcher();
	if (!launcher) {
		return 0;
	}
	dir = ZSTR_VAL(launcher);
	dir_len = ZSTR_LEN(launcher);
	while (dir_len > 0 && dir[dir_len - 1] != '/') {
		dir_len--;
	}
	if (dir_len == 0) {
		zend_string_release(launcher);
		return 0;
	}
	snprintf(runner_path, sizeof(runner_path),
		"%.*ssubprocess-stdin-runner.php", (int) dir_len, dir);
	zend_string_release(launcher);
	if (stat(runner_path, &st) != 0 || !S_ISREG(st.st_mode)) {
		return 0;
	}

	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	array_init(&new_argv);
	zv = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
	if (!zv) {
		zval_ptr_dtor(&new_argv);
		return 0;
	}
	ZVAL_COPY(&z_copy, zv);
	zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
	ZVAL_STRING(&z_f, "-f");
	ZVAL_STRING(&z_runner, runner_path);
	zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_f);
	zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_runner);
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv) {
			continue;
		}
		if (Z_TYPE_P(zv) == IS_STRING && Z_STRLEN_P(zv) == 2
			&& Z_STRVAL_P(zv)[0] == '-' && Z_STRVAL_P(zv)[1] == 'f'
		) {
			zval *script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);

			if (raidkon_exec_zv_is_native_subprocess_job_path(script_zv)) {
				idx++;
				continue;
			}
		}
		if (raidkon_exec_zv_is_native_subprocess_job_path(zv)) {
			continue;
		}
		ZVAL_COPY(&z_copy, zv);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
	}
	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_argv_uses_stdin_runner_script(zval *argv)
{
	zend_ulong num, idx;
	zval *zv, *script_zv;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx + 1 < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING
			|| Z_STRLEN_P(zv) != 2
			|| Z_STRVAL_P(zv)[0] != '-'
			|| Z_STRVAL_P(zv)[1] != 'f'
		) {
			continue;
		}
		script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);
		if (!script_zv || Z_TYPE_P(script_zv) != IS_STRING) {
			continue;
		}
		if (strstr(Z_STRVAL_P(script_zv), "subprocess-stdin-runner.php") != NULL) {
			return 1;
		}
	}

	return 0;
}

bool raidkon_exec_inject_proc_quiet_ini(zval *argv)
{
	zval new_argv, z_copy;
	zend_ulong idx, new_idx = 0;
	zend_ulong num;
	zval *zv;
	bool need_display_errors = 0;
	bool need_pcov_off = !raidkon_exec_argv_has_d_ini_value(argv, "pcov.enabled");
	bool need_deprecation_off = !raidkon_exec_argv_has_d_ini_value(argv, "error_reporting");
	bool need_fs_chdir_off = 0;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	(void) raidkon_exec_rewrite_quiet_stdin_to_runner_script(argv);
	need_fs_chdir_off = !raidkon_exec_argv_has_d_ini_value(argv, "fs.chdir");
	need_display_errors = 1;
	if (!need_pcov_off && !need_deprecation_off && !need_fs_chdir_off
		&& !need_display_errors
	) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	if (num < 1) {
		return 0;
	}

	array_init(&new_argv);
	zv = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
	if (zv) {
		ZVAL_COPY(&z_copy, zv);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
	}
	if (need_display_errors || need_pcov_off || need_deprecation_off
		|| need_fs_chdir_off
	) {
		zval z_dflag, z_dval, z_startup_flag, z_startup_val, z_log_flag, z_log_val;

		if (need_display_errors) {
			ZVAL_STRING(&z_dflag, "-d");
			ZVAL_STRING(&z_dval, "display_errors=0");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dflag);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dval);
			ZVAL_STRING(&z_startup_flag, "-d");
			ZVAL_STRING(&z_startup_val, "display_startup_errors=0");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_startup_flag);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_startup_val);
			ZVAL_STRING(&z_log_flag, "-d");
			ZVAL_STRING(&z_log_val, "log_errors=0");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_log_flag);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_log_val);
		}
		if (need_fs_chdir_off) {
			ZVAL_STRING(&z_dflag, "-d");
			ZVAL_STRING(&z_dval, "fs.chdir=");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dflag);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dval);
		}
		if (need_pcov_off) {
			ZVAL_STRING(&z_dflag, "-d");
			ZVAL_STRING(&z_dval, "pcov.enabled=0");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dflag);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dval);
		}
		if (need_deprecation_off) {
			ZVAL_STRING(&z_dflag, "-d");
			ZVAL_STRING(&z_dval, "error_reporting=22527");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dflag);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_dval);
		}
	}
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv) {
			continue;
		}
		if (need_pcov_off
			&& raidkon_exec_argv_index_is_d_ini_name(argv, idx, "pcov.enabled")
		) {
			idx++;
			continue;
		}
		if (need_deprecation_off
			&& raidkon_exec_argv_index_is_d_ini_name(argv, idx, "error_reporting")
		) {
			idx++;
			continue;
		}
		if (need_display_errors
			&& (raidkon_exec_argv_index_is_d_ini_name(argv, idx, "display_errors")
				|| raidkon_exec_argv_index_is_d_ini_name(argv, idx, "display_startup_errors")
				|| raidkon_exec_argv_index_is_d_ini_name(argv, idx, "log_errors"))
		) {
			idx++;
			continue;
		}
		if (need_fs_chdir_off
			&& raidkon_exec_argv_index_is_d_ini_name(argv, idx, "fs.chdir")
		) {
			idx++;
			continue;
		}
		ZVAL_COPY(&z_copy, zv);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
	}
	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

bool raidkon_exec_proc_open_should_quiet_stdin_job(zval *argv, zval *descriptor_spec)
{
	zend_ulong num, idx;
	zval *zv;

	if (!argv || Z_TYPE_P(argv) != IS_ARRAY
		|| !raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)
	) {
		return 0;
	}
	if (raidkon_exec_argv_has_subprocess_entry(argv)) {
		return 1;
	}
	if (!raidkon_exec_argv0_is_php_interpreter(argv, NULL)) {
		return 0;
	}
	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx + 1 < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING
			|| Z_STRLEN_P(zv) != 2
			|| Z_STRVAL_P(zv)[0] != '-'
			|| Z_STRVAL_P(zv)[1] != 'f'
		) {
			continue;
		}
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);
		if (raidkon_exec_zv_is_native_subprocess_job_path(zv)) {
			continue;
		}

		return 0;
	}
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (zv && Z_TYPE_P(zv) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(zv), "--")
		) {
			return 1;
		}
	}

	if (!raidkon_exec_argv_has_execute_target(argv)) {
		return 1;
	}

	return raidkon_exec_argv_has_native_subprocess_job_target(argv);
}

bool raidkon_exec_proc_open_should_quiet_stdin_command(zval *command, zval *descriptor_spec)
{
	zval argv_from_string;
	bool result = 0;

	if (!command || !descriptor_spec) {
		return 0;
	}
	if (Z_TYPE_P(command) == IS_ARRAY) {
		return raidkon_exec_proc_open_should_quiet_stdin_job(command, descriptor_spec);
	}
	if (Z_TYPE_P(command) != IS_STRING
		|| !raidkon_exec_tokenize_proc_command_string(Z_STR_P(command), &argv_from_string)
	) {
		return 0;
	}
	result = raidkon_exec_proc_open_should_quiet_stdin_job(&argv_from_string, descriptor_spec);
	zval_ptr_dtor(&argv_from_string);

	return result;
}

static bool raidkon_exec_rewrite_php_noscript_stdin_proc_argv(zval *argv, zend_string *launcher)
{
	zval new_argv, z_launcher, z_entry, z_stdin, z_copy;
	zend_ulong idx, new_idx = 0;
	zend_ulong num;
	zval *zv;

	if (!launcher || ZSTR_LEN(launcher) == 0 || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}
	if (!raidkon_exec_argv0_is_php_interpreter(argv, launcher)) {
		return 0;
	}
	if (raidkon_exec_argv_has_execute_target(argv)) {
		return 0;
	}

	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	if (num < 1) {
		return 0;
	}

	array_init(&new_argv);
	ZVAL_STR_COPY(&z_launcher, launcher);
	ZVAL_STRING(&z_entry, "--subprocess-entry");
	ZVAL_STRING(&z_stdin, "-");
	if (raidkon_exec_launcher_is_embed_host(launcher)) {
		/* [php, flags...] → [phpbin, --subprocess-entry, -, flags...] without collapse. */
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_stdin);
		for (idx = 1; idx < num; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
	} else {
		for (idx = 0; idx < num; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_stdin);
	}
	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_rewrite_php_dash_f_proc_argv(zval *argv, zend_string *launcher)
{
	zval new_argv, z_launcher, z_entry, z_copy;
	zend_ulong idx, new_idx = 0;
	zend_ulong dash_f_idx = (zend_ulong) -1;
	zend_ulong script_idx = (zend_ulong) -1;
	zend_ulong num;
	zval *zv, *script_zv;

	if (!launcher || ZSTR_LEN(launcher) == 0 || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}

	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx + 1 < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv || Z_TYPE_P(zv) != IS_STRING
			|| Z_STRLEN_P(zv) != 2
			|| Z_STRVAL_P(zv)[0] != '-'
			|| Z_STRVAL_P(zv)[1] != 'f'
		) {
			continue;
		}
		script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx + 1);
		if (!raidkon_exec_arg_is_script_path(script_zv)) {
			continue;
		}
		if (raidkon_exec_path_under_mount(Z_STR_P(script_zv))) {
			return 0;
		}
		dash_f_idx = idx;
		script_idx = idx + 1;
		break;
	}
	if (dash_f_idx == (zend_ulong) -1) {
		return 0;
	}
	if (dash_f_idx >= 2) {
		zval *prev = zend_hash_index_find(Z_ARRVAL_P(argv), dash_f_idx - 1);

		if (prev && Z_TYPE_P(prev) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(prev), "--subprocess-entry")
		) {
			return 0;
		}
	}

	array_init(&new_argv);
	ZVAL_STR_COPY(&z_launcher, launcher);
	ZVAL_STRING(&z_entry, "--subprocess-entry");
	script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), script_idx);
	if (!script_zv) {
		zval_ptr_dtor(&z_launcher);
		zval_ptr_dtor(&z_entry);
		zval_ptr_dtor(&new_argv);
		return 0;
	}
	if (raidkon_exec_launcher_is_embed_host(launcher)) {
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
		ZVAL_COPY(&z_copy, script_zv);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		for (idx = script_idx + 1; idx < num; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			if (Z_TYPE_P(zv) == IS_STRING
				&& Z_STRLEN_P(zv) == 2
				&& Z_STRVAL_P(zv)[0] == '-'
				&& Z_STRVAL_P(zv)[1] == 'd'
			) {
				idx++;
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
	} else {
		for (idx = 0; idx < num; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			if (idx == dash_f_idx) {
				zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
				zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
				ZVAL_COPY(&z_copy, script_zv);
				zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
				idx = script_idx;
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
	}
	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_mount_relative_script_zval(zval *script_zv, zval *rel_out)
{
	zval substr_args[2], ltrim_args[2], substr_res, ltrim_res;
	size_t mount_len = raidkon_mount_registry_primary_len();

	if (!script_zv || Z_TYPE_P(script_zv) != IS_STRING
		|| !raidkon_exec_path_under_mount(Z_STR_P(script_zv))
	) {
		return 0;
	}

	ZVAL_STR_COPY(&substr_args[0], Z_STR_P(script_zv));
	ZVAL_LONG(&substr_args[1], (zend_long) mount_len);
	if (!raidkon_exec_call_string_function("substr", substr_args, 2, &substr_res)
		|| Z_TYPE(substr_res) != IS_STRING
	) {
		zval_ptr_dtor(&substr_args[0]);
		zval_ptr_dtor(&substr_args[1]);
		zval_ptr_dtor(&substr_res);
		return 0;
	}
	zval_ptr_dtor(&substr_args[0]);
	zval_ptr_dtor(&substr_args[1]);

	ZVAL_COPY(&ltrim_args[0], &substr_res);
	ZVAL_STRING(&ltrim_args[1], "/");
	if (!raidkon_exec_call_string_function("ltrim", ltrim_args, 2, &ltrim_res)
		|| Z_TYPE(ltrim_res) != IS_STRING
	) {
		zval_ptr_dtor(&ltrim_args[0]);
		zval_ptr_dtor(&ltrim_args[1]);
		zval_ptr_dtor(&substr_res);
		zval_ptr_dtor(&ltrim_res);
		return 0;
	}
	zval_ptr_dtor(&ltrim_args[0]);
	zval_ptr_dtor(&ltrim_args[1]);
	zval_ptr_dtor(&substr_res);
	ZVAL_COPY_VALUE(rel_out, &ltrim_res);

	return 1;
}

static bool raidkon_exec_rewrite_php_external_script_proc_argv(zval *argv, zend_string *launcher)
{
	zval new_argv, z_launcher, z_entry, z_copy;
	zend_ulong idx, new_idx = 0;
	zend_ulong script_idx = (zend_ulong) -1;
	zend_ulong num;
	zval *zv;

	if (!launcher || ZSTR_LEN(launcher) == 0 || Z_TYPE_P(argv) != IS_ARRAY) {
		return 0;
	}

	num = zend_hash_num_elements(Z_ARRVAL_P(argv));
	for (idx = 1; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!raidkon_exec_arg_is_script_path(zv)) {
			continue;
		}
		if (idx > 1) {
			zval *flag = zend_hash_index_find(Z_ARRVAL_P(argv), idx - 1);

			if (flag && Z_TYPE_P(flag) == IS_STRING
				&& Z_STRLEN_P(flag) == 2
				&& Z_STRVAL_P(flag)[0] == '-'
				&& Z_STRVAL_P(flag)[1] == 'f'
			) {
				continue;
			}
		}
		if (raidkon_exec_path_under_mount(Z_STR_P(zv))) {
			if (!raidkon_exec_launcher_is_embed_host(launcher)) {
				return 0;
			}
			script_idx = idx;
			break;
		}
		if (Z_STRVAL_P(zv)[0] == '/') {
			if (!raidkon_exec_launcher_is_embed_host(launcher)) {
				/* /tmp probes and other out-of-mount scripts must keep argv (no launcher rewrite). */
				return 0;
			}
			script_idx = idx;
			break;
		}
		script_idx = idx;
		break;
	}
	if (script_idx == (zend_ulong) -1) {
		return 0;
	}
	if (script_idx >= 2) {
		zval *prev = zend_hash_index_find(Z_ARRVAL_P(argv), script_idx - 1);

		if (prev && Z_TYPE_P(prev) == IS_STRING
			&& zend_string_equals_literal(Z_STR_P(prev), "--subprocess-entry")
		) {
			return 0;
		}
	}

	array_init(&new_argv);
	if (raidkon_exec_launcher_is_embed_host(launcher)) {
		ZVAL_STR_COPY(&z_launcher, launcher);
		ZVAL_STRING(&z_entry, "--subprocess-entry");
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
		for (idx = 1; idx < script_idx; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_entry);
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), script_idx);
		if (!zv) {
			zval_ptr_dtor(&new_argv);
			return 0;
		}
		if (!raidkon_exec_mount_relative_script_zval(zv, &z_copy)) {
			ZVAL_COPY(&z_copy, zv);
		}
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		for (idx = script_idx + 1; idx < num; idx++) {
			zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
			if (!zv) {
				continue;
			}
			ZVAL_COPY(&z_copy, zv);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
		}
		zval_ptr_dtor(argv);
		ZVAL_COPY_VALUE(argv, &new_argv);

		return 1;
	}

	ZVAL_STR_COPY(&z_launcher, launcher);
	for (idx = 0; idx < num; idx++) {
		zv = zend_hash_index_find(Z_ARRVAL_P(argv), idx);
		if (!zv) {
			continue;
		}
		if (idx == script_idx) {
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_launcher);
			if (!raidkon_exec_mount_relative_script_zval(zv, &z_copy)) {
				ZVAL_COPY(&z_copy, zv);
			}
			zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
			continue;
		}
		ZVAL_COPY(&z_copy, zv);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), new_idx++, &z_copy);
	}
	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);

	return 1;
}

static bool raidkon_exec_rewrite_mount_proc_argv(zval *argv)
{
	zval *script_zv;
	zend_string *launcher = NULL;
	size_t mount_len = raidkon_mount_registry_primary_len();
	const char *mount = raidkon_mount_registry_primary();

	if (!mount || mount_len == 0) {
		return 0;
	}

	if (Z_TYPE_P(argv) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL_P(argv)) < 2) {
		return 0;
	}

	script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), 1);
	if (!script_zv || Z_TYPE_P(script_zv) != IS_STRING
		|| ZSTR_LEN(Z_STR_P(script_zv)) <= mount_len + 1
		|| memcmp(ZSTR_VAL(Z_STR_P(script_zv)), mount, mount_len) != 0
		|| ZSTR_VAL(Z_STR_P(script_zv))[mount_len] != '/'
	) {
		launcher = raidkon_exec_resolve_runner_launcher();
		if (launcher) {
			bool rewritten = raidkon_exec_rewrite_launcher_proc_argv(argv, launcher);

			if (!rewritten) {
				rewritten = raidkon_exec_rewrite_php_stdin_proc_argv(argv, launcher);
			}
			if (!rewritten) {
				rewritten = raidkon_exec_rewrite_php_dash_f_proc_argv(argv, launcher);
			}
			if (!rewritten) {
				rewritten = raidkon_exec_rewrite_php_external_script_proc_argv(argv, launcher);
			}
			if (!rewritten) {
				rewritten = raidkon_exec_rewrite_php_noscript_stdin_proc_argv(argv, launcher);
			}
			if (rewritten) {
				raidkon_exec_collapse_embed_subprocess_argv(argv, launcher);
			}
			zend_string_release(launcher);
			return rewritten;
		}

		return 0;
	}

	if (!raidkon_exec_rewrite_mount_spec_argv(argv)) {
		return 0;
	}

	script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), 1);
	if (script_zv && Z_TYPE_P(script_zv) == IS_STRING) {
		raidkon_exec_collapse_embed_subprocess_argv(argv, Z_STR_P(script_zv));
	}

	return 1;
}

static bool raidkon_exec_cwd_under_pack_mount(zval *cwd)
{
	return raidkon_mount_cwd_under_primary(cwd);
}

static zval *raidkon_exec_proc_open_effective_cwd(zval *cwd, zval *cwd_buf)
{
	zend_string *launcher;

	if (!raidkon_exec_cwd_under_pack_mount(cwd)) {
		return cwd;
	}

	launcher = raidkon_exec_resolve_runner_launcher();
	if (!launcher) {
		return cwd;
	}

	if (raidkon_exec_launcher_is_embed_host(launcher)) {
		zend_string_release(launcher);
		return cwd;
	}

	{
		const char *slash = strrchr(ZSTR_VAL(launcher), '/');
		size_t dir_len = slash ? (size_t) (slash - ZSTR_VAL(launcher)) : ZSTR_LEN(launcher);

		if (dir_len == 0) {
			zend_string_release(launcher);
			return cwd;
		}

		ZVAL_STRINGL(cwd_buf, ZSTR_VAL(launcher), dir_len);
		zend_string_release(launcher);

		return cwd_buf;
	}
}

static zend_object *raidkon_exec_spec_from_string(zend_string *command)
{
	zval args[1], ret;

	if (!command || ZSTR_LEN(command) == 0) {
		return NULL;
	}

	ZVAL_STR(&args[0], command);
	ZVAL_UNDEF(&ret);
	if (raidkon_exec_call_static(raidkon_unified_exec_spec_compiler_ce, "fromString", args, 1, &ret) != SUCCESS
		|| Z_TYPE(ret) != IS_OBJECT
	) {
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		return NULL;
	}

	/* ret владеет объектом; без addref возвращённый указатель висел бы на
	 * zval, который умирает на выходе из функции. */
	GC_ADDREF(Z_OBJ(ret));

	return Z_OBJ(ret);
}

static zend_object *raidkon_exec_option_shell_capture(zend_bool capture_stderr)
{
	zval args[13], ret;
	zend_object *mode = raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);

	ZVAL_OBJ(&args[0], mode);
	ZVAL_FALSE(&args[1]);
	ZVAL_FALSE(&args[2]);
	ZVAL_TRUE(&args[3]);
	ZVAL_BOOL(&args[4], capture_stderr);
	ZVAL_FALSE(&args[5]);
	ZVAL_FALSE(&args[6]);
	ZVAL_TRUE(&args[7]);
	ZVAL_FALSE(&args[8]);
	ZVAL_NULL(&args[9]);
	ZVAL_NULL(&args[10]);
	ZVAL_NULL(&args[11]);
	ZVAL_NULL(&args[12]);

	object_init_ex(&ret, raidkon_unified_exec_option_ce);
	if (raidkon_unified_exec_option_ce->constructor) {
		zend_call_known_function(
			raidkon_unified_exec_option_ce->constructor,
			Z_OBJ(ret),
			raidkon_unified_exec_option_ce,
			NULL,
			13,
			args,
			NULL
		);
	}
	for (int i = 0; i < 13; i++) {
		zval_ptr_dtor(&args[i]);
	}

	return Z_OBJ(ret);
}

static zend_object *raidkon_exec_run_spec(zend_object *spec, zend_object *option)
{
	zval args[2], ret;

	ZVAL_OBJ(&args[0], spec);
	ZVAL_OBJ(&args[1], option);
	/* ret определяем до вызова: при FAILURE callee его не пишет, а следующая
	 * проверка читала бы мусор со стека. */
	ZVAL_UNDEF(&ret);
	if (raidkon_exec_call_static(raidkon_unified_exec_execute_ce, "run", args, 2, &ret) != SUCCESS
		|| Z_TYPE(ret) != IS_OBJECT
	) {
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		return NULL;
	}

	/* ret — владелец объекта; без addref возвращённый указатель висел бы
	 * на zval, который умирает на выходе из функции. */
	GC_ADDREF(Z_OBJ(ret));

	return Z_OBJ(ret);
}

static zend_string *raidkon_exec_response_stdout(zend_object *response)
{
	zval ret;
	zend_function *fn = zend_hash_str_find_ptr(
		&response->ce->function_table, "getStdout", sizeof("getStdout") - 1
	);

	if (!fn) {
		return ZSTR_EMPTY_ALLOC();
	}
	ZVAL_UNDEF(&ret);
	zend_call_known_function(fn, response, response->ce, &ret, 0, NULL, NULL);
	if (Z_TYPE(ret) != IS_STRING) {
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		return ZSTR_EMPTY_ALLOC();
	}
	{
		zend_string *out = zend_string_copy(Z_STR(ret));

		zval_ptr_dtor(&ret);
		return out;
	}
}

static zend_long raidkon_exec_response_exit_code(zend_object *response)
{
	zval ret;
	zend_function *fn = zend_hash_str_find_ptr(
		&response->ce->function_table, "getExitCode", sizeof("getExitCode") - 1
	);
	zend_long code = -1;

	if (!fn) {
		return -1;
	}
	ZVAL_UNDEF(&ret);
	zend_call_known_function(fn, response, response->ce, &ret, 0, NULL, NULL);
	if (Z_TYPE(ret) == IS_LONG) {
		code = Z_LVAL(ret);
	}
	if (Z_TYPE(ret) != IS_UNDEF) {
		zval_ptr_dtor(&ret);
	}
	return code;
}

static bool raidkon_exec_shell_should_passthrough_native(zend_string *cmd)
{
	const char *s = ZSTR_VAL(cmd);

	if (ZSTR_LEN(cmd) == 0) {
		return 0;
	}
	if (strstr(s, "-n") == NULL || strstr(s, "extension=") == NULL) {
		return 0;
	}

	return 1;
}

/* Команда содержит PHP-исполнение.
 *
 * Разбор в ExecuteSpec нужен только для PHP-команд: полифилл переписывает
 * php-запуск на launcher, чтобы тот работал внутри монтирования. Обычные
 * утилиты (id, echo, which) исполнять через spec бессмысленно — run_spec их не
 * выполняет и возвращает пустой stdout. Замер в embed-воркере: exec('echo hi')
 * давал false, shell_exec('echo hi') давал NULL, а proc_open('id -u') работал и
 * возвращал 1000. Из-за этого SystemDceSecurityProvider не мог получить uid, и
 * три теста ramsey-uuid падали с DceSecurityException. */
static bool raidkon_exec_command_uses_php(zend_string *cmd)
{
	const char *s;
	size_t len;

	if (!cmd || ZSTR_LEN(cmd) == 0) {
		return 0;
	}
	s = ZSTR_VAL(cmd);
	len = ZSTR_LEN(cmd);

	if (strstr(s, "<?php") != NULL) {
		return 1;
	}
	if (strstr(s, ".php") != NULL) {
		return 1;
	}
	/* Имя бинарника php в любом месте строки: /usr/bin/php, php8.4, php -r. */
	if (strstr(s, "php") != NULL) {
		return 1;
	}

	return 0;
}

static bool raidkon_exec_should_passthrough_native_exec(zend_string *cmd)
{
	zif_handler orig = raidkon_unified_orig_exec;

	if (!orig) {
		return 0;
	}
	if (!raidkon_exec_is_embed_host()) {
		return 1;
	}

	if (raidkon_exec_shell_should_passthrough_native(cmd)) {
		return 1;
	}
	/* Не-PHP команда исполняется нативно.
	 *
	 * Разбор в ExecuteSpec переписывает php-запуск на launcher, и только для
	 * этого он нужен. Обычные утилиты через spec не исполняются: замер в
	 * embed-воркере дал exec('echo hi') === false и
	 * shell_exec('echo hi') === NULL при работающем proc_open('id -u').
	 * Отсюда DceSecurityException в трёх тестах ramsey-uuid: провайдер берёт
	 * uid через shell_exec('id -u'). */
	return !raidkon_exec_command_uses_php(cmd);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_exec, 0, 1, MAY_BE_STRING|MAY_BE_FALSE)
	ZEND_ARG_INFO(0, command)
	ZEND_ARG_INFO(1, output)
	ZEND_ARG_INFO(1, result_code)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_exec)
{
	zval *command, *output = NULL, *result_code = NULL;
	zend_string *cmd;
	zend_object *spec, *option, *response;
	zend_string *stdout_s;
	zend_long exit_code;

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_ZVAL(command)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(output)
		Z_PARAM_ZVAL(result_code)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(command) != IS_STRING || Z_STRLEN_P(command) == 0) {
		RETURN_FALSE;
	}
	cmd = Z_STR_P(command);
	if (raidkon_exec_should_passthrough_native_exec(cmd)) {		zval native_args[3], native_ret;
		uint32_t num_args = 1;

		ZVAL_COPY(&native_args[0], command);
		/* Аргументы exec() объявлены byref (ZEND_ARG_INFO(1, …)), поэтому от
		 * вызывающего приходит IS_REFERENCE. Передавать её надо КАК ЕСТЬ:
		 * ZVAL_NEW_REF создавал новую reference вокруг значения, нативный exec
		 * писал в неё, а переменная вызывающего оставалась NULL. Из-за этого
		 * `if ($result != 0) markTestSkipped(...)` не срабатывал (NULL != 0 —
		 * false), и тесты с проверкой внешних утилит падали вместо skip. */
		if (output) {
			if (Z_TYPE_P(output) == IS_REFERENCE) {
				ZVAL_COPY(&native_args[1], output);
			} else {
				ZVAL_NEW_REF(&native_args[1], raidkon_exec_byref_out_param(output));
			}
			num_args = 2;
			if (result_code) {
				if (Z_TYPE_P(result_code) == IS_REFERENCE) {
					ZVAL_COPY(&native_args[2], result_code);
				} else {
					ZVAL_NEW_REF(&native_args[2], raidkon_exec_byref_out_param(result_code));
				}
				num_args = 3;
			}
		} else if (result_code) {
			if (Z_TYPE_P(result_code) == IS_REFERENCE) {
				ZVAL_COPY(&native_args[1], result_code);
			} else {
				ZVAL_NEW_REF(&native_args[1], raidkon_exec_byref_out_param(result_code));
			}
			num_args = 2;
		}

		if (raidkon_unified_exec_native_call("exec", native_args, num_args, &native_ret) != SUCCESS) {
			zval_ptr_dtor(&native_args[0]);
			if (num_args >= 2) {
				zval_ptr_dtor(&native_args[1]);
			}
			if (num_args >= 3) {
				zval_ptr_dtor(&native_args[2]);
			}
			RETURN_FALSE;
		}

		zval_ptr_dtor(&native_args[0]);
		if (num_args >= 2) {
			zval_ptr_dtor(&native_args[1]);
		}
		if (num_args >= 3) {
			zval_ptr_dtor(&native_args[2]);
		}
		ZVAL_COPY_VALUE(return_value, &native_ret);
		return;
	}
	spec = raidkon_exec_spec_from_string(cmd);
	if (!spec) {
		RETURN_FALSE;
	}
	option = raidkon_exec_option_shell_capture(0);
	response = raidkon_exec_run_spec(spec, option);
	if (!response) {
		RETURN_FALSE;
	}

	stdout_s = raidkon_exec_response_stdout(response);
	exit_code = raidkon_exec_response_exit_code(response);

	if (output) {
		zval explode_fn, explode_args[2], lines;
		zval *out_slot = raidkon_exec_byref_out_param(output);
		ZVAL_STRING(&explode_fn, "explode");
		ZVAL_STRING(&explode_args[0], "\n");
		ZVAL_STR_COPY(&explode_args[1], stdout_s);
		call_user_function(EG(function_table), NULL, &explode_fn, &lines, 2, explode_args);
		zval_ptr_dtor(&explode_fn);
		zval_ptr_dtor(&explode_args[0]);
		zval_ptr_dtor(&explode_args[1]);
		zval_ptr_dtor(out_slot);
		ZVAL_COPY_VALUE(out_slot, &lines);
	}
	if (result_code) {
		/* Писать надо в значение reference, а не в сам zval: exec()
		 * объявлен с ZEND_ARG_INFO(1, result_code), и передаётся сюда
		 * IS_REFERENCE. Раньше dtor+ZVAL_LONG делались на обёртке, и
		 * переменная вызывающего оставалась NULL. Из-за этого
		 * `if ($result != 0) markTestSkipped(...)` в тестах не срабатывал:
		 * NULL != 0 — это false, и вместо skip шло падение
		 * (Monolog\Processor\MercurialProcessorTest). */
		zval *rc_slot = raidkon_exec_byref_out_param(result_code);
		zval_ptr_dtor(rc_slot);
		ZVAL_LONG(rc_slot, exit_code);
	}

	if (ZSTR_LEN(stdout_s) == 0) {
		zend_string_release(stdout_s);
		if (exit_code == 0) {
			RETURN_EMPTY_STRING();
		}
		RETURN_FALSE;
	}

	{
		const char *last_nl = strrchr(ZSTR_VAL(stdout_s), '\n');
		if (last_nl && last_nl[1] != '\0') {
			RETVAL_STRINGL(last_nl + 1, ZSTR_LEN(stdout_s) - (size_t) (last_nl + 1 - ZSTR_VAL(stdout_s)));
		} else if (last_nl) {
			RETVAL_STRINGL(ZSTR_VAL(stdout_s), (size_t) (last_nl - ZSTR_VAL(stdout_s)));
		} else {
			RETVAL_STR(zend_string_copy(stdout_s));
		}
		zend_string_release(stdout_s);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_system, 0, 1, MAY_BE_STRING|MAY_BE_FALSE)
	ZEND_ARG_INFO(0, command)
	ZEND_ARG_INFO(1, result_code)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_system)
{
	zval *command, *result_code = NULL;
	zend_object *spec, *option, *response;
	zend_string *stdout_s;
	zend_long exit_code;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(command)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(result_code)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(command) != IS_STRING) {
		RETURN_FALSE;
	}
	spec = raidkon_exec_spec_from_string(Z_STR_P(command));
	if (!spec) {
		RETURN_FALSE;
	}

	{
		zval args[13], opt_zv;
		zend_object *mode = raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);
		ZVAL_OBJ(&args[0], mode);
		ZVAL_TRUE(&args[1]);
		ZVAL_FALSE(&args[2]);
		ZVAL_TRUE(&args[3]);
		ZVAL_FALSE(&args[4]);
		ZVAL_FALSE(&args[5]);
		ZVAL_FALSE(&args[6]);
		ZVAL_TRUE(&args[7]);
		ZVAL_FALSE(&args[8]);
		ZVAL_NULL(&args[9]);
		ZVAL_NULL(&args[10]);
		ZVAL_NULL(&args[11]);
		ZVAL_NULL(&args[12]);
		object_init_ex(&opt_zv, raidkon_unified_exec_option_ce);
		if (raidkon_unified_exec_option_ce->constructor) {
			zend_call_known_function(raidkon_unified_exec_option_ce->constructor, Z_OBJ(opt_zv), raidkon_unified_exec_option_ce, NULL, 13, args, NULL);
		}
		option = Z_OBJ(opt_zv);
	}

	response = raidkon_exec_run_spec(spec, option);
	if (!response) {
		RETURN_FALSE;
	}
	stdout_s = raidkon_exec_response_stdout(response);
	exit_code = raidkon_exec_response_exit_code(response);
	if (result_code) {
		zval_ptr_dtor(result_code);
		ZVAL_LONG(result_code, exit_code);
	}
	if (ZSTR_LEN(stdout_s) == 0) {
		zend_string_release(stdout_s);
		if (exit_code == 0) {
			RETURN_EMPTY_STRING();
		}
		RETURN_FALSE;
	}
	RETVAL_STR(stdout_s);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_shell_exec, 0, 1, MAY_BE_STRING|MAY_BE_FALSE|MAY_BE_NULL)
	ZEND_ARG_INFO(0, command)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_shell_exec)
{
	zval *command;
	zend_object *spec, *option, *response;
	zend_string *stdout_s;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(command)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(command) != IS_STRING) {
		RETURN_NULL();
	}
	/* Не-PHP команда исполняется нативно, как в обычном PHP.
	 *
	 * Разбор в ExecuteSpec нужен только для php-запуска: полифилл переписывает
	 * его на launcher. Обычные утилиты через spec не исполняются — замер в
	 * embed-воркере дал shell_exec('echo hi') === NULL при работающем
	 * proc_open('id -u') === "1000". Из-за этого SystemDceSecurityProvider не
	 * получал uid, и три теста ramsey-uuid падали с DceSecurityException. */
	if (raidkon_exec_is_embed_host()
		&& (!raidkon_exec_go_embed_bridge_present()
			|| !raidkon_exec_command_uses_php(Z_STR_P(command)))) {
		zval native_args[1], native_ret;

		ZVAL_COPY(&native_args[0], command);
		if (raidkon_unified_exec_native_call("shell_exec", native_args, 1, &native_ret) != SUCCESS) {
			zval_ptr_dtor(&native_args[0]);
			RETURN_NULL();
		}
		zval_ptr_dtor(&native_args[0]);
		if (Z_TYPE(native_ret) == IS_STRING) {
			RETURN_STR(Z_STR(native_ret));
		}
		RETURN_NULL();
	}
	spec = raidkon_exec_spec_from_string(Z_STR_P(command));
	if (!spec) {
		RETURN_NULL();
	}
	option = raidkon_exec_option_shell_capture(0);
	response = raidkon_exec_run_spec(spec, option);
	if (!response) {
		RETURN_NULL();
	}
	stdout_s = raidkon_exec_response_stdout(response);
	if (ZSTR_LEN(stdout_s) == 0) {
		zend_string_release(stdout_s);
		RETURN_NULL();
	}
	RETVAL_STR(stdout_s);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_passthru, 0, 1, MAY_BE_FALSE|MAY_BE_NULL)
	ZEND_ARG_INFO(0, command)
	ZEND_ARG_INFO(1, result_code)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_passthru)
{
	zval *command, *result_code = NULL;
	zend_object *spec, *option, *response;
	zend_long exit_code;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(command)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(result_code)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(command) != IS_STRING) {
		RETURN_FALSE;
	}
	spec = raidkon_exec_spec_from_string(Z_STR_P(command));
	if (!spec) {
		RETURN_FALSE;
	}

	{
		zval args[13], opt_zv;
		zend_object *mode = raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);
		ZVAL_OBJ(&args[0], mode);
		ZVAL_TRUE(&args[1]);
		ZVAL_FALSE(&args[2]);
		ZVAL_FALSE(&args[3]);
		ZVAL_FALSE(&args[4]);
		ZVAL_FALSE(&args[5]);
		ZVAL_FALSE(&args[6]);
		ZVAL_TRUE(&args[7]);
		ZVAL_FALSE(&args[8]);
		ZVAL_NULL(&args[9]);
		ZVAL_NULL(&args[10]);
		ZVAL_NULL(&args[11]);
		ZVAL_NULL(&args[12]);
		object_init_ex(&opt_zv, raidkon_unified_exec_option_ce);
		if (raidkon_unified_exec_option_ce->constructor) {
			zend_call_known_function(raidkon_unified_exec_option_ce->constructor, Z_OBJ(opt_zv), raidkon_unified_exec_option_ce, NULL, 13, args, NULL);
		}
		option = Z_OBJ(opt_zv);
	}

	response = raidkon_exec_run_spec(spec, option);
	if (!response) {
		RETURN_FALSE;
	}
	exit_code = raidkon_exec_response_exit_code(response);
	if (result_code) {
		zval_ptr_dtor(result_code);
		ZVAL_LONG(result_code, exit_code);
	}
	RETURN_NULL();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_escapeshellarg, 0, 1, IS_STRING)
	ZEND_ARG_INFO(0, arg)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_escapeshellarg)
{
	zval *arg, native_args[1], native_ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(arg)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&native_args[0], arg);
	raidkon_unified_exec_native_call("escapeshellarg", native_args, 1, &native_ret);
	zval_ptr_dtor(&native_args[0]);
	if (Z_TYPE(native_ret) == IS_STRING) {
		RETURN_STR(Z_STR(native_ret));
	}
	RETURN_EMPTY_STRING();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_escapeshellcmd, 0, 1, IS_STRING)
	ZEND_ARG_INFO(0, command)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_escapeshellcmd)
{
	zval *command, native_args[1], native_ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(command)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&native_args[0], command);
	raidkon_unified_exec_native_call("escapeshellcmd", native_args, 1, &native_ret);
	zval_ptr_dtor(&native_args[0]);
	if (Z_TYPE(native_ret) == IS_STRING) {
		RETURN_STR(Z_STR(native_ret));
	}
	RETURN_EMPTY_STRING();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_exec_command_arg, 0, 1, IS_OBJECT, 1)
	ZEND_ARG_INFO(0, command)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_command_arg)
{
	zval *command;
	zend_object *spec;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(command)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(command) != IS_STRING || Z_STRLEN_P(command) == 0) {
		RETURN_NULL();
	}
	spec = raidkon_exec_spec_from_string(Z_STR_P(command));
	if (!spec) {
		RETURN_NULL();
	}
	RETURN_OBJ(spec);
}

bool raidkon_exec_tokenize_command_string(zend_string *cmd, zval *argv_out)
{
	const char *s = ZSTR_VAL(cmd);
	size_t len = ZSTR_LEN(cmd);
	size_t i = 0;
	zend_string *token;

	array_init(argv_out);
	while (i < len) {
		char quote = 0;

		while (i < len && (s[i] == ' ' || s[i] == '\t')) {
			i++;
		}
		if (i >= len) {
			break;
		}
		if (s[i] == '\'' || s[i] == '"') {
			quote = s[i++];
		}

		token = zend_string_alloc(len - i, 0);
		{
			size_t tlen = 0;

			while (i < len) {
				if (quote) {
					if (s[i] == quote) {
						i++;
						break;
					}
					ZSTR_VAL(token)[tlen++] = s[i++];
					continue;
				}
				if (s[i] == ' ' || s[i] == '\t' || s[i] == '\'' || s[i] == '"') {
					break;
				}
				ZSTR_VAL(token)[tlen++] = s[i++];
			}
			ZSTR_LEN(token) = tlen;
			ZSTR_VAL(token)[tlen] = '\0';
		}
		if (ZSTR_LEN(token) > 0) {
			add_next_index_str(argv_out, token);
		} else {
			zend_string_release(token);
		}
	}

	return zend_hash_num_elements(Z_ARRVAL_P(argv_out)) > 0;
}

static bool raidkon_exec_command_string_needs_shell(zend_string *cmd)
{
	const char *s = ZSTR_VAL(cmd);
	size_t len = ZSTR_LEN(cmd);

	for (size_t i = 0; i < len; i++) {
		switch (s[i]) {
			case '|':
			case '&':
			case ';':
			case '>':
			case '<':
			case '`':
			case '$':
			case '*':
			case '?':
			case '(':
			case ')':
				return 1;
		}
	}

	return 0;
}

static zend_object *raidkon_exec_parse_proc_open_command(zval *command)
{
	zval args[1], ret;

	ZVAL_UNDEF(&ret);
	if (Z_TYPE_P(command) == IS_ARRAY) {
		ZVAL_COPY(&args[0], command);
		if (raidkon_exec_call_static(raidkon_unified_exec_spec_compiler_ce, "fromArgv", args, 1, &ret) != SUCCESS
			|| Z_TYPE(ret) != IS_OBJECT
		) {
			zval_ptr_dtor(&args[0]);
			if (Z_TYPE(ret) != IS_UNDEF) {
				zval_ptr_dtor(&ret);
			}
			return NULL;
		}
		zval_ptr_dtor(&args[0]);
		GC_ADDREF(Z_OBJ(ret));

		return Z_OBJ(ret);
	}

	if (Z_TYPE_P(command) != IS_STRING) {
		return NULL;
	}

	ZVAL_COPY(&args[0], command);
	if (raidkon_exec_call_static(raidkon_unified_exec_spec_compiler_ce, "fromString", args, 1, &ret) != SUCCESS
		|| Z_TYPE(ret) != IS_OBJECT
	) {
		zval_ptr_dtor(&args[0]);
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		return NULL;
	}
	zval_ptr_dtor(&args[0]);
	GC_ADDREF(Z_OBJ(ret));

	return Z_OBJ(ret);
}

static zend_bool raidkon_exec_descriptor_spec_is_pipe_only(zval *descriptor_spec)
{
	zval *spec;

	if (!descriptor_spec || Z_TYPE_P(descriptor_spec) != IS_ARRAY) {
		return 0;
	}
	if (zend_hash_num_elements(Z_ARRVAL_P(descriptor_spec)) == 0) {
		return 0;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(descriptor_spec), spec) {
		zval *kind;
		if (Z_TYPE_P(spec) != IS_ARRAY) {
			return 0;
		}
		kind = zend_hash_index_find(Z_ARRVAL_P(spec), 0);
		if (!kind || Z_TYPE_P(kind) != IS_STRING || !zend_string_equals_literal(Z_STR_P(kind), "pipe")) {
			return 0;
		}
	} ZEND_HASH_FOREACH_END();

	return 1;
}

static zend_bool raidkon_exec_descriptor_has_index(zval *descriptor_spec, zend_long index)
{
	zval *spec = zend_hash_index_find(Z_ARRVAL_P(descriptor_spec), (zend_ulong) index);

	return spec && Z_TYPE_P(spec) == IS_ARRAY;
}

static zend_bool raidkon_exec_descriptor_redirects_stderr(zval *descriptor_spec)
{
	zval *spec, *kind, *target;

	if (!raidkon_exec_descriptor_has_index(descriptor_spec, 2)) {
		return 0;
	}
	spec = zend_hash_index_find(Z_ARRVAL_P(descriptor_spec), 2);
	kind = zend_hash_index_find(Z_ARRVAL_P(spec), 0);
	target = zend_hash_index_find(Z_ARRVAL_P(spec), 1);
	return kind && Z_TYPE_P(kind) == IS_STRING && zend_string_equals_literal(Z_STR_P(kind), "redirect")
		&& target && Z_TYPE_P(target) == IS_LONG && Z_LVAL_P(target) == 1;
}

static zend_object *raidkon_exec_option_from_descriptor_spec(zval *command, zval *descriptor_spec, zval *cwd, zval *env)
{
	zval args[13], opt_zv, ret;
	zend_object *mode;

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] option_from_descriptor_spec enter\n");
	}

	mode = Z_TYPE_P(command) == IS_ARRAY
		? raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 2)
		: raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] option_from_descriptor_spec mode=%p\n", (void *) mode);
	}

	ZVAL_OBJ_COPY(&args[0], mode);
	ZVAL_FALSE(&args[1]);
	ZVAL_FALSE(&args[2]);
	ZVAL_BOOL(&args[3], raidkon_exec_descriptor_has_index(descriptor_spec, 1));
	ZVAL_BOOL(&args[4], raidkon_exec_descriptor_has_index(descriptor_spec, 2) && !raidkon_exec_descriptor_redirects_stderr(descriptor_spec));
	ZVAL_TRUE(&args[5]);
	ZVAL_BOOL(&args[6], raidkon_exec_descriptor_has_index(descriptor_spec, 0));
	ZVAL_FALSE(&args[7]);
	ZVAL_BOOL(&args[8], raidkon_exec_descriptor_redirects_stderr(descriptor_spec));
	if (cwd && Z_TYPE_P(cwd) == IS_STRING && Z_STRLEN_P(cwd) > 0) {
		ZVAL_COPY(&args[9], cwd);
	} else {
		ZVAL_NULL(&args[9]);
	}
	if (env && Z_TYPE_P(env) == IS_ARRAY) {
		ZVAL_COPY(&args[10], env);
	} else {
		ZVAL_NULL(&args[10]);
	}
	ZVAL_NULL(&args[11]);
	ZVAL_NULL(&args[12]);

	object_init_ex(&opt_zv, raidkon_unified_exec_option_ce);
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] option_from_descriptor_spec object ok\n");
	}
	if (raidkon_unified_exec_option_ce->constructor) {
		zend_call_known_function(raidkon_unified_exec_option_ce->constructor, Z_OBJ(opt_zv), raidkon_unified_exec_option_ce, &ret, 13, args, NULL);
	}
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] option_from_descriptor_spec ctor done ex=%d\n", EG(exception) ? 1 : 0);
	}
	for (int i = 0; i < 13; i++) {
		zval_ptr_dtor(&args[i]);
	}

	return Z_OBJ(opt_zv);
}

static zend_object *raidkon_exec_resolve_unified_process(zval *handle)
{
	zend_object *handler;

	if (Z_TYPE_P(handle) != IS_RESOURCE) {
		return NULL;
	}

	handler = raidkon_unified_process_resource_get_handler(handle);
	if (!handler || !raidkon_unified_exec_execute_process_interface_ce
		|| !instanceof_function(handler->ce, raidkon_unified_exec_execute_process_interface_ce)
	) {
		return NULL;
	}

	return handler;
}

static void raidkon_exec_fill_proc_pipes_from_process(zend_object *process, zval *pipes_out)
{
	zval pipes_ret, export, *stream_zv;
	zend_ulong idx;
	zend_function *get_pipes_fn, *export_fn;

	pipes_out = raidkon_exec_byref_out_param(pipes_out);
	array_init(pipes_out);
	get_pipes_fn = raidkon_exec_lookup_method(process->ce, "getPipes");
	if (!get_pipes_fn) {
		return;
	}
	zend_call_known_function(get_pipes_fn, process, process->ce, &pipes_ret, 0, NULL, NULL);
	if (Z_TYPE(pipes_ret) != IS_OBJECT) {
		zval_ptr_dtor(&pipes_ret);
		return;
	}
	export_fn = raidkon_exec_lookup_method(Z_OBJCE(pipes_ret), "toExportProcArray");
	if (!export_fn) {
		zval_ptr_dtor(&pipes_ret);
		return;
	}
	zend_call_known_function(export_fn, Z_OBJ(pipes_ret), Z_OBJCE(pipes_ret), &export, 0, NULL, NULL);
	if (Z_TYPE(export) != IS_ARRAY) {
		zval_ptr_dtor(&pipes_ret);
		zval_ptr_dtor(&export);
		return;
	}

	{
		zend_ulong _h;
		zend_string *_key;
		ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(export), _h, _key, stream_zv) {
			idx = _h;
			zval resource;
			if (stream_zv && Z_TYPE_P(stream_zv) == IS_OBJECT) {
				raidkon_exec_stream_to_resource(stream_zv, &resource);
				if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
					fprintf(stderr, "[embed] fill_proc_pipes stream[%lu] res_type=%d ex=%d\n",
						(unsigned long) idx, (int) Z_TYPE(resource), EG(exception) ? 1 : 0);
					fflush(stderr);
				}
				if (Z_TYPE(resource) == IS_RESOURCE) {
					add_index_zval(pipes_out, (zend_long) idx, &resource);
				}
				zval_ptr_dtor(&resource);
			}
		} ZEND_HASH_FOREACH_END();
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] fill_proc_pipes before pipes_ret dtor\n");
		fflush(stderr);
	}

	/* Keep ProcessPipes refs until proc_close; pipe resources hold their own
	 * handler zvals (ProxyNativeStream → embed stream). Early release() here
	 * could drop the last ref while export is still being torn down. */
	zval_ptr_dtor(&pipes_ret);

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] fill_proc_pipes before export dtor\n");
		fflush(stderr);
	}

	zval_ptr_dtor(&export);

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] fill_proc_pipes done\n");
		fflush(stderr);
	}
}

static zend_result raidkon_exec_proc_open_native(
	zval *command,
	zval *descriptor_spec,
	zval *pipes,
	zval *cwd,
	zval *env,
	zval *options,
	zval *return_value
)
{
	zval native_args[6], opts;

	ZVAL_COPY(&native_args[0], command);
	ZVAL_COPY(&native_args[1], descriptor_spec);
	if (Z_TYPE_P(pipes) == IS_REFERENCE) {
		ZVAL_COPY(&native_args[2], pipes);
	} else {
		ZVAL_MAKE_REF(pipes);
		ZVAL_COPY(&native_args[2], pipes);
	}
	if (cwd) {
		ZVAL_COPY(&native_args[3], cwd);
	} else {
		ZVAL_NULL(&native_args[3]);
	}
	if (env) {
		ZVAL_COPY(&native_args[4], env);
	} else {
		ZVAL_NULL(&native_args[4]);
	}
	if (options && Z_TYPE_P(options) != IS_UNDEF) {
		ZVAL_COPY(&native_args[5], options);
	} else {
		array_init(&opts);
		ZVAL_COPY_VALUE(&native_args[5], &opts);
	}

	if (raidkon_unified_exec_native_call("proc_open", native_args, 6, return_value) != SUCCESS) {
		zval_ptr_dtor(&native_args[0]);
		zval_ptr_dtor(&native_args[1]);
		zval_ptr_dtor(&native_args[2]);
		zval_ptr_dtor(&native_args[3]);
		zval_ptr_dtor(&native_args[4]);
		zval_ptr_dtor(&native_args[5]);
		return FAILURE;
	}

	zval_ptr_dtor(&native_args[0]);
	zval_ptr_dtor(&native_args[1]);
	zval_ptr_dtor(&native_args[2]);
	zval_ptr_dtor(&native_args[3]);
	zval_ptr_dtor(&native_args[4]);
	zval_ptr_dtor(&native_args[5]);
	return SUCCESS;
}

static void raidkon_exec_proc_open_native_fallback(
	zval *command,
	zval *descriptor_spec,
	zval *pipes,
	zval *cwd,
	zval *env,
	zval *options,
	zval *return_value
)
{
	zval native_opts;

	if (options) {
		ZVAL_COPY(&native_opts, options);
	} else {
		array_init(&native_opts);
	}
	if (raidkon_exec_proc_open_native(command, descriptor_spec, pipes, cwd, env, &native_opts, return_value) != SUCCESS) {
		zval_ptr_dtor(&native_opts);
		RETVAL_FALSE;
	}
	zval_ptr_dtor(&native_opts);
}

static zend_result raidkon_exec_proc_open_direct_argv_native(
	zval *argv,
	zval *descriptor_spec,
	zval *pipes,
	zval *cwd,
	zval *env,
	zval *options,
	zval *return_value
)
{
	zval native_args[6], opts;

	ZVAL_COPY(&native_args[0], argv);
	ZVAL_COPY(&native_args[1], descriptor_spec);
	if (Z_TYPE_P(pipes) == IS_REFERENCE) {
		ZVAL_COPY(&native_args[2], pipes);
	} else {
		ZVAL_MAKE_REF(pipes);
		ZVAL_COPY(&native_args[2], pipes);
	}
	if (cwd) {
		ZVAL_COPY(&native_args[3], cwd);
	} else {
		ZVAL_NULL(&native_args[3]);
	}
	if (env) {
		ZVAL_COPY(&native_args[4], env);
	} else {
		ZVAL_NULL(&native_args[4]);
	}
	if (options && Z_TYPE_P(options) != IS_UNDEF) {
		ZVAL_COPY(&native_args[5], options);
	} else {
		array_init(&opts);
		add_assoc_bool(&opts, "bypass_shell", 1);
		ZVAL_COPY_VALUE(&native_args[5], &opts);
	}

	if (raidkon_unified_exec_native_call("proc_open", native_args, 6, return_value) != SUCCESS) {
		zval_ptr_dtor(&native_args[0]);
		zval_ptr_dtor(&native_args[1]);
		zval_ptr_dtor(&native_args[2]);
		zval_ptr_dtor(&native_args[3]);
		zval_ptr_dtor(&native_args[4]);
		zval_ptr_dtor(&native_args[5]);
		return FAILURE;
	}

	zval_ptr_dtor(&native_args[0]);
	zval_ptr_dtor(&native_args[1]);
	zval_ptr_dtor(&native_args[2]);
	zval_ptr_dtor(&native_args[3]);
	zval_ptr_dtor(&native_args[4]);
	zval_ptr_dtor(&native_args[5]);

	return Z_TYPE_P(return_value) == IS_RESOURCE
		|| Z_TYPE_P(return_value) == IS_OBJECT
		? SUCCESS
		: FAILURE;
}

static void raidkon_exec_stream_to_resource(zval *stream, zval *return_value)
{
	zval args[1];

	ZVAL_COPY(&args[0], stream);
	if (raidkon_exec_call_user("raidkon\\unified\\polyfill\\stream\\toResource", args, 1, return_value) != SUCCESS) {
		ZVAL_NULL(return_value);
	}
	zval_ptr_dtor(&args[0]);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_proc_pipes_from_process, 0, 1, IS_ARRAY)
	ZEND_ARG_OBJ_INFO(0, process, ExecuteProcessInterface, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_proc_pipes_from_process)
{
	zend_object *process;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS(process, raidkon_unified_exec_execute_process_ce)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_fill_proc_pipes_from_process(process, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_to_resource, 0, 1, MAY_BE_RESOURCE|MAY_BE_FALSE)
	ZEND_ARG_INFO(0, res)
	ZEND_ARG_INFO(1, pipes)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_to_resource)
{
	zval *res, *pipes = NULL;
	zval create_args[1], create_ret, process_zv;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(res)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(pipes)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(res) == IS_RESOURCE && raidkon_unified_process_resource_is(res)) {
		RETURN_ZVAL(res, 1, 0);
	}

	if (raidkon_exec_native_backed_proc_iface_ce && Z_TYPE_P(res) == IS_OBJECT
		&& instanceof_function(Z_OBJCE_P(res), raidkon_exec_native_backed_proc_iface_ce)
	) {
		zend_call_known_function(
			zend_hash_str_find_ptr(&Z_OBJCE_P(res)->function_table, "getNativeResource", sizeof("getNativeResource") - 1),
			Z_OBJ_P(res), Z_OBJCE_P(res), return_value, 0, NULL, NULL
		);
		return;
	}

	if (Z_TYPE_P(res) == IS_OBJECT && instanceof_function(Z_OBJCE_P(res), raidkon_unified_exec_execute_process_ce)) {
		if (pipes) {
			raidkon_exec_fill_proc_pipes_from_process(Z_OBJ_P(res), pipes);
		}
		ZVAL_OBJ(&create_args[0], Z_OBJ_P(res));
		raidkon_exec_call_user("raidkon\\unified\\polyfill\\exec\\createResource", create_args, 1, &create_ret);
		ZVAL_UNDEF(&create_args[0]);
		RETVAL_COPY_VALUE(&create_ret);
		ZVAL_UNDEF(&create_ret);
		return;
	}

	if (raidkon_exec_execute_response_iface_ce && Z_TYPE_P(res) == IS_OBJECT
		&& instanceof_function(Z_OBJCE_P(res), raidkon_exec_execute_response_iface_ce)
	) {
		zval has_ctrl, process_ret;
		zend_function *has_ctrl_fn = zend_hash_str_find_ptr(
			&Z_OBJCE_P(res)->function_table, "hasProcessControl", sizeof("hasProcessControl") - 1
		);
		zend_function *get_process_fn = zend_hash_str_find_ptr(
			&Z_OBJCE_P(res)->function_table, "getProcess", sizeof("getProcess") - 1
		);

		/* Интерфейс регистрируется из C и не гарантирует наличие метода у
		 * каждого наследника. zend_call_known_function(NULL, …) — это вызов
		 * через нулевой указатель: с USE_ZEND_ALLOC=0 он даёт SIGSEGV addr=0x0.
		 * Плюс приёмники надо определить до вызова: при пропуске (или
		 * исключении) их dtor ниже освобождал бы мусор со стека. */
		if (has_ctrl_fn) {
			ZVAL_UNDEF(&has_ctrl);
			zend_call_known_function(has_ctrl_fn, Z_OBJ_P(res), Z_OBJCE_P(res), &has_ctrl, 0, NULL, NULL);
		} else {
			ZVAL_FALSE(&has_ctrl);
		}
		if (get_process_fn) {
			ZVAL_UNDEF(&process_ret);
			zend_call_known_function(get_process_fn, Z_OBJ_P(res), Z_OBJCE_P(res), &process_ret, 0, NULL, NULL);
		} else {
			ZVAL_UNDEF(&process_ret);
		}
		if (Z_TYPE(has_ctrl) != IS_TRUE || Z_TYPE(process_ret) != IS_OBJECT) {
			if (pipes) {
				zval_ptr_dtor(pipes);
				array_init(pipes);
			}
			zval_ptr_dtor(&has_ctrl);
			zval_ptr_dtor(&process_ret);
			RETURN_FALSE;
		}
		zval_ptr_dtor(&has_ctrl);
		ZVAL_COPY_VALUE(&process_zv, &process_ret);
		if (pipes) {
			raidkon_exec_fill_proc_pipes_from_process(Z_OBJ(process_zv), pipes);
		}
		ZVAL_COPY(&create_args[0], &process_zv);
		raidkon_exec_call_user("raidkon\\unified\\polyfill\\exec\\createResource", create_args, 1, &create_ret);
		ZVAL_UNDEF(&create_args[0]);
		zval_ptr_dtor(&process_zv);
		RETVAL_COPY_VALUE(&create_ret);
		ZVAL_UNDEF(&create_ret);
		return;
	}

	zend_throw_exception(
		raidkon_unified_exceptions_exec_exception_ce,
		"toResource(): expected unified process resource, ExecuteProcessInterface or ExecuteResponseInterface",
		0
	);
	RETURN_THROWS();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_proc_open, 0, 3, MAY_BE_RESOURCE|MAY_BE_FALSE)
	ZEND_ARG_INFO(0, command)
	ZEND_ARG_INFO(0, descriptor_spec)
	ZEND_ARG_INFO(1, pipes)
	ZEND_ARG_INFO(0, cwd)
	ZEND_ARG_INFO(0, env)
	ZEND_ARG_INFO(0, options)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_proc_open)
{
	zval *command, *descriptor_spec, *pipes, *cwd = NULL, *env = NULL, *options = NULL;
	zend_object *spec = NULL, *option = NULL, *response, *process;
	zval run_args[2], response_ret, process_ret, has_ctrl, create_args[1], resource_ret;
	zval argv_from_string, *command_argv = NULL;
	zval proc_open_mounted_env, proc_open_mounted_cwd;
	bool proc_open_mounted_env_active = 0;
	bool proc_open_mounted_cwd_active = 0;
	zif_handler orig = raidkon_unified_orig_proc_open;

	ZVAL_UNDEF(&response_ret);
	ZVAL_UNDEF(&process_ret);
	ZVAL_UNDEF(&has_ctrl);
	ZVAL_UNDEF(&resource_ret);
	ZVAL_UNDEF(&create_args[0]);
	ZVAL_UNDEF(&run_args[0]);
	ZVAL_UNDEF(&run_args[1]);
	ZVAL_UNDEF(&argv_from_string);
	ZVAL_UNDEF(&proc_open_mounted_env);
	ZVAL_UNDEF(&proc_open_mounted_cwd);

	ZEND_PARSE_PARAMETERS_START(3, 6)
		Z_PARAM_ZVAL(command)
		Z_PARAM_ZVAL(descriptor_spec)
		Z_PARAM_ZVAL(pipes)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(cwd)
		Z_PARAM_ZVAL(env)
		Z_PARAM_ZVAL(options)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_exec_proc_open_should_use_polyfill(cwd)) {
		zval command_work, argv_from_string;
		zval *effective_command = command;
		zval real_cwd;
		bool real_cwd_active = 0;
		bool need_dtor = 0;
		char real_cwd_path[4096];

		/* Статический embed: cwd теста — виртуальный /container/app, на диске его нет.
		 * libc-cwd остаётся каталогом phpbin, оттуда ./phpbin запускается. */
		if (raidkon_exec_is_embed_host()
			&& (!cwd || Z_TYPE_P(cwd) != IS_STRING || Z_STRLEN_P(cwd) == 0
				|| access(Z_STRVAL_P(cwd), X_OK) != 0)
			&& getcwd(real_cwd_path, sizeof(real_cwd_path)) != NULL
		) {
			ZVAL_STRING(&real_cwd, real_cwd_path);
			cwd = &real_cwd;
			real_cwd_active = 1;
		}

		if (Z_TYPE_P(command) == IS_ARRAY
			&& raidkon_exec_proc_open_should_quiet_stdin_job(command, descriptor_spec)
		) {
			ZVAL_COPY(&command_work, command);
			if (raidkon_exec_inject_proc_quiet_ini(&command_work)) {
				(void) 0;
			}
			effective_command = &command_work;
			need_dtor = 1;
		} else if (Z_TYPE_P(command) == IS_STRING
			&& raidkon_exec_tokenize_proc_command_string(Z_STR_P(command), &argv_from_string)
			&& raidkon_exec_proc_open_should_quiet_stdin_job(&argv_from_string, descriptor_spec)
		) {
			if (raidkon_exec_inject_proc_quiet_ini(&argv_from_string)) {
				(void) 0;
			}
			effective_command = &argv_from_string;
			need_dtor = 1;
		}

		if (real_cwd_active || need_dtor || !orig) {
			raidkon_exec_proc_open_native_fallback(
				effective_command, descriptor_spec, pipes, cwd, env, options, return_value
			);
		} else {
			orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
		}
		if (need_dtor) {
			zval_ptr_dtor(effective_command);
		}
		if (real_cwd_active) {
			zval_ptr_dtor(&real_cwd);
		}
		return;
	}

	{
		zval command_work, argv_from_string;
		zval *effective_command = command;
		bool need_dtor = 0;

		if (Z_TYPE_P(command) == IS_ARRAY
			&& raidkon_exec_proc_open_should_quiet_stdin_job(command, descriptor_spec)
		) {
			ZVAL_COPY(&command_work, command);
			if (raidkon_exec_inject_proc_quiet_ini(&command_work)) {
				(void) 0;
			}
			effective_command = &command_work;
			need_dtor = 1;
		} else if (Z_TYPE_P(command) == IS_STRING
			&& !raidkon_exec_command_string_needs_shell(Z_STR_P(command))
			&& raidkon_exec_tokenize_command_string(Z_STR_P(command), &argv_from_string)
			&& raidkon_exec_proc_open_should_quiet_stdin_job(&argv_from_string, descriptor_spec)
		) {
			if (raidkon_exec_inject_proc_quiet_ini(&argv_from_string)) {
				(void) 0;
			}
			effective_command = &argv_from_string;
			need_dtor = 1;
		}
		if (need_dtor) {
			if (!raidkon_exec_is_embed_host()
				|| raidkon_exec_argv_uses_stdin_runner_script(effective_command)
			) {
				raidkon_exec_proc_open_native_fallback(
					effective_command, descriptor_spec, pipes, cwd, env, options, return_value
				);
				zval_ptr_dtor(effective_command);
				return;
			}
			zval_ptr_dtor(effective_command);
		}
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] polyfill_proc_open enter\n");
		if (Z_TYPE_P(command) == IS_STRING) {
			fprintf(stderr, "[embed] proc_open command_str=%.*s\n",
				(int) Z_STRLEN_P(command), Z_STRVAL_P(command));
		}
	}

	if (Z_TYPE_P(command) == IS_STRING
		&& raidkon_exec_command_string_needs_shell(Z_STR_P(command))
	) {
		if (!raidkon_exec_is_embed_host()) {
			if (orig) {
				orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
				return;
			}
			raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
			return;
		}
		array_init(&argv_from_string);
		add_next_index_str(&argv_from_string, zend_string_init("/bin/sh", sizeof("/bin/sh") - 1, 0));
		add_next_index_str(&argv_from_string, zend_string_init("-c", sizeof("-c") - 1, 0));
		Z_ADDREF_P(command);
		add_next_index_zval(&argv_from_string, command);
		spec = raidkon_exec_spec_from_argv(&argv_from_string);
		zval_ptr_dtor(&argv_from_string);
		if (!spec) {
			raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
			return;
		}
		goto proc_open_execute_registry;
	}

	if (Z_TYPE_P(descriptor_spec) == IS_ARRAY
		&& zend_hash_num_elements(Z_ARRVAL_P(descriptor_spec)) == 0
	) {
		if (orig) {
			orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			return;
		}
		RETURN_FALSE;
	}

	if (Z_TYPE_P(command) == IS_STRING && !command_argv) {
		if (!raidkon_exec_command_string_needs_shell(Z_STR_P(command))
			&& raidkon_exec_tokenize_command_string(Z_STR_P(command), &argv_from_string)
		) {
			command_argv = &argv_from_string;
		} else {
			zval_ptr_dtor(&argv_from_string);
			spec = raidkon_exec_parse_proc_open_command(command);
		}
	}

	if (command_argv || Z_TYPE_P(command) == IS_ARRAY) {
		zval command_copy, cwd_buf, env_buf, *effective_cwd, *effective_env = env;
		bool rewritten;

		if (command_argv) {
			ZVAL_COPY(&command_copy, command_argv);
		} else {
			ZVAL_COPY(&command_copy, command);
		}
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
			&& Z_TYPE(command_copy) == IS_ARRAY
		) {
			raidkon_exec_diag_proc_open_argv("input", &command_copy, descriptor_spec);
		}
		rewritten = raidkon_exec_rewrite_mount_proc_argv(&command_copy);
		if (!rewritten) {
			rewritten = raidkon_exec_try_embed_noscript_stdin_rewrite(&command_copy);
		}
		if (raidkon_exec_proc_open_should_quiet_stdin_job(&command_copy, descriptor_spec)) {
			if (raidkon_exec_inject_proc_quiet_ini(&command_copy)) {
				(void) 0;
			}
		}
		if (rewritten) {
			raidkon_exec_diag_proc_open_argv("rewritten", &command_copy, descriptor_spec);
		}
		effective_cwd = raidkon_exec_proc_open_effective_cwd(cwd, &cwd_buf);
		if (rewritten) {
			raidkon_exec_mount_subprocess_env(env, &env_buf);
			effective_env = &env_buf;
			if (raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)) {
				raidkon_exec_mark_stdin_bridge_env(effective_env);
			}
		}
		raidkon_exec_rewrite_embed_subprocess_argv_for_native_spawn(&command_copy);
		if (!rewritten && raidkon_exec_embed_host_blocks_unrewritten_native(&command_copy)) {
			/* fall through to ExecuteRegistry — never spawn native PHP without rewrite. */
		} else if (rewritten && raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)
			&& raidkon_exec_is_embed_host()
		) {
			/* Embed host stdin pipes always need Execute::run (unified proc pipes / stream_select). */
		} else if (raidkon_exec_is_embed_host()
			&& raidkon_exec_proc_open_should_quiet_stdin_job(&command_copy, descriptor_spec)
		) {
			/* PHPUnit @runInSeparateProcess: stdin proxy via EmbedExecuter, not native phpbin argv. */
		} else if (raidkon_exec_proc_open_direct_argv_native(&command_copy, descriptor_spec, pipes, effective_cwd, effective_env, options, return_value) == SUCCESS) {
			if (effective_env == &env_buf) {
				zval_ptr_dtor(&env_buf);
			}
			if (effective_cwd == &cwd_buf) {
				zval_ptr_dtor(&cwd_buf);
			}
			zval_ptr_dtor(&command_copy);
			if (command_argv) {
				zval_ptr_dtor(&argv_from_string);
			}
			if (spec) {
				OBJ_RELEASE(spec);
			}
			return;
		}
		if (rewritten) {
			if (!raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)) {
				raidkon_exec_proc_open_native_fallback(&command_copy, descriptor_spec, pipes, effective_cwd, effective_env, options, return_value);
				if (Z_TYPE_P(return_value) == IS_RESOURCE || Z_TYPE_P(return_value) == IS_OBJECT) {
					if (effective_env == &env_buf) {
						zval_ptr_dtor(&env_buf);
					}
					if (effective_cwd == &cwd_buf) {
						zval_ptr_dtor(&cwd_buf);
					}
					zval_ptr_dtor(&command_copy);
					if (command_argv) {
						zval_ptr_dtor(&argv_from_string);
					}
					if (spec) {
						OBJ_RELEASE(spec);
					}
					return;
				}
			}
			if (!spec) {
				spec = raidkon_exec_spec_from_argv(&command_copy);
			}
			if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
				fprintf(stderr, "[embed] proc_open spec_from_argv=%p\n", (void *) spec);
				if (spec) {
					zval *parsed = raidkon_exec_read_property(spec, "parsed");

					if (parsed && Z_TYPE_P(parsed) == IS_OBJECT) {
						fprintf(stderr, "[embed] proc_open spec parsed=%s\n", Z_OBJCE_P(parsed)->name->val);
					}
				}
			}
			if (spec) {
				raidkon_exec_promote_mounted_env(
					&env_buf, effective_env,
					&proc_open_mounted_env, &proc_open_mounted_env_active, &env
				);
				if (effective_cwd == &cwd_buf) {
					ZVAL_COPY(&proc_open_mounted_cwd, &cwd_buf);
					proc_open_mounted_cwd_active = 1;
					cwd = &proc_open_mounted_cwd;
					zval_ptr_dtor(&cwd_buf);
				}
				if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
					fprintf(stderr, "[embed] proc_open goto execute_registry\n");
				}
				zval_ptr_dtor(&command_copy);
				if (command_argv) {
					zval_ptr_dtor(&argv_from_string);
					command_argv = NULL;
				}
				goto proc_open_execute_registry;
			}
		}
		if (command_argv) {
			if (!rewritten && raidkon_exec_embed_host_blocks_unrewritten_native(&command_copy)) {
				/* spec нужен до освобождения command_copy: ниже он строится из
				 * него, а после dtor это была бы работа с освобождённой памятью. */
				if (!spec) {
					spec = Z_TYPE_P(command) == IS_STRING
						? raidkon_exec_parse_proc_open_command(command)
						: raidkon_exec_spec_from_argv(&command_copy);
				}
				zval_ptr_dtor(&command_copy);
				zval_ptr_dtor(&argv_from_string);
				command_argv = NULL;
				/* command_copy освобождён выше, поэтому ниже его трогать нельзя:
				 * следующий блок проверяет blocks_unrewritten_native(&command_copy)
				 * и делает dtor — это было чтение освобождённой памяти и двойное
				 * освобождение, то есть порча кучи (zend_mm_heap corrupted) на
				 * каждом proc_open не-PHP команды. Уходим в реестр исполнения
				 * сразу; если spec собрать не удалось — нативный fallback. */
				if (spec) {
					goto proc_open_execute_registry;
				}
				raidkon_exec_proc_open_native_fallback(
					command, descriptor_spec, pipes, cwd, env, options, return_value
				);
				return;
			} else {
			raidkon_exec_proc_open_native_fallback(&command_copy, descriptor_spec, pipes, cwd, env, options, return_value);
			zval_ptr_dtor(&command_copy);
			zval_ptr_dtor(&argv_from_string);
			if (spec) {
				OBJ_RELEASE(spec);
			}
			return;
			}
		}
		if (!command_argv
			&& raidkon_exec_is_embed_host()
			&& (
				(!rewritten && raidkon_exec_embed_host_blocks_unrewritten_native(&command_copy))
				|| raidkon_exec_proc_open_should_quiet_stdin_job(&command_copy, descriptor_spec)
			)
		) {
			if (!spec) {
				spec = raidkon_exec_spec_from_argv(&command_copy);
			}
			if (spec) {
				if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
					fprintf(stderr, "[embed] proc_open embed array route execute_registry\n");
				}
				raidkon_exec_promote_mounted_env(
					&env_buf, effective_env,
					&proc_open_mounted_env, &proc_open_mounted_env_active, &env
				);
				zval_ptr_dtor(&command_copy);
				goto proc_open_execute_registry;
			}
		}
		if (effective_env == &env_buf) {
			zval_ptr_dtor(&env_buf);
		}
		if (effective_cwd == &cwd_buf) {
			zval_ptr_dtor(&cwd_buf);
		}
		zval_ptr_dtor(&command_copy);
		if (!command_argv) {
			if (orig) {
				orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
				return;
			}
			RETURN_FALSE;
		}
	}

	if (!spec && Z_TYPE_P(command) == IS_STRING) {
		spec = raidkon_exec_parse_proc_open_command(command);
	}

	if (!spec) {
		if (command_argv) {
			zval_ptr_dtor(&argv_from_string);
		}
		raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
		return;
	}

	{
		zval *argv = raidkon_exec_read_property(spec, "argv");
		zval argv_copy;

		if (argv && Z_TYPE_P(argv) == IS_ARRAY && !command_argv) {
			zval env_buf, cwd_buf, *effective_cwd, *effective_env = env;
			bool rewritten;
			bool fallthrough_execute = 0;

			ZVAL_COPY(&argv_copy, argv);
			rewritten = raidkon_exec_rewrite_mount_proc_argv(&argv_copy);
			if (!rewritten) {
				rewritten = raidkon_exec_try_embed_noscript_stdin_rewrite(&argv_copy);
			}
			if (raidkon_exec_proc_open_should_quiet_stdin_job(&argv_copy, descriptor_spec)) {
				if (raidkon_exec_inject_proc_quiet_ini(&argv_copy)) {
					(void) 0;
				}
			}
			if (rewritten) {
				raidkon_exec_diag_proc_open_argv("rewritten", &argv_copy, descriptor_spec);
			}
			effective_cwd = raidkon_exec_proc_open_effective_cwd(cwd, &cwd_buf);
			if (rewritten) {
				raidkon_exec_mount_subprocess_env(env, &env_buf);
				effective_env = &env_buf;
				if (raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)) {
					raidkon_exec_mark_stdin_bridge_env(effective_env);
				}
			}
			raidkon_exec_rewrite_embed_subprocess_argv_for_native_spawn(&argv_copy);
			if (!rewritten && raidkon_exec_embed_host_blocks_unrewritten_native(&argv_copy)) {
				fallthrough_execute = 1;
			} else if (rewritten && raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)
				&& raidkon_exec_is_embed_host()
			) {
				fallthrough_execute = 1;
			} else if (raidkon_exec_proc_open_direct_argv_native(&argv_copy, descriptor_spec, pipes, effective_cwd, effective_env, options, return_value) != SUCCESS) {
				raidkon_exec_proc_open_native_fallback(
					&argv_copy, descriptor_spec, pipes,
					rewritten ? effective_cwd : cwd,
					rewritten ? effective_env : env,
					options, return_value
				);
			}
			if (fallthrough_execute) {
				raidkon_exec_promote_mounted_env(
					&env_buf, effective_env,
					&proc_open_mounted_env, &proc_open_mounted_env_active, &env
				);
			} else if (effective_env == &env_buf) {
				zval_ptr_dtor(&env_buf);
			}
			if (effective_cwd == &cwd_buf) {
				zval_ptr_dtor(&cwd_buf);
			}
			zval_ptr_dtor(&argv_copy);
			if (!fallthrough_execute) {
				OBJ_RELEASE(spec);
				return;
			}
		}
	}

	if (command_argv) {
		zval_ptr_dtor(&argv_from_string);
	}

	{
		zend_string *embed_launcher = raidkon_exec_resolve_runner_launcher();
		zval *embed_argv = raidkon_exec_read_property(spec, "argv");

		if (embed_launcher && raidkon_exec_launcher_is_embed_host(embed_launcher)
			&& embed_argv && Z_TYPE_P(embed_argv) == IS_ARRAY
		) {
			zval argv_copy, env_buf, cwd_buf, *effective_cwd, *effective_env = env;
			bool rewritten;
			bool fallthrough_execute = 0;

			ZVAL_COPY(&argv_copy, embed_argv);
			rewritten = raidkon_exec_rewrite_mount_proc_argv(&argv_copy);
			if (!rewritten) {
				rewritten = raidkon_exec_try_embed_noscript_stdin_rewrite(&argv_copy);
			}
			if (raidkon_exec_proc_open_should_quiet_stdin_job(&argv_copy, descriptor_spec)) {
				if (raidkon_exec_inject_proc_quiet_ini(&argv_copy)) {
					(void) 0;
				}
			}
			if (rewritten) {
				raidkon_exec_diag_proc_open_argv("rewritten", &argv_copy, descriptor_spec);
			}
			effective_cwd = raidkon_exec_proc_open_effective_cwd(cwd, &cwd_buf);
			if (rewritten) {
				raidkon_exec_mount_subprocess_env(env, &env_buf);
				effective_env = &env_buf;
				if (raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)) {
					raidkon_exec_mark_stdin_bridge_env(effective_env);
				}
			}
			raidkon_exec_rewrite_embed_subprocess_argv_for_native_spawn(&argv_copy);
			if (!rewritten && raidkon_exec_embed_host_blocks_unrewritten_native(&argv_copy)) {
				fallthrough_execute = 1;
			} else if (rewritten && raidkon_exec_descriptor_spec_has_stdin_pipe(descriptor_spec)
				&& raidkon_exec_is_embed_host()
			) {
				fallthrough_execute = 1;
			} else if (raidkon_exec_proc_open_direct_argv_native(&argv_copy, descriptor_spec, pipes, effective_cwd, effective_env, options, return_value) != SUCCESS) {
				raidkon_exec_proc_open_native_fallback(
					&argv_copy, descriptor_spec, pipes,
					rewritten ? effective_cwd : cwd,
					rewritten ? effective_env : env,
					options, return_value
				);
			}
			if (fallthrough_execute) {
				raidkon_exec_promote_mounted_env(
					&env_buf, effective_env,
					&proc_open_mounted_env, &proc_open_mounted_env_active, &env
				);
			} else if (effective_env == &env_buf) {
				zval_ptr_dtor(&env_buf);
			}
			if (effective_cwd == &cwd_buf) {
				zval_ptr_dtor(&cwd_buf);
			}
			zval_ptr_dtor(&argv_copy);
			zend_string_release(embed_launcher);
			if (!fallthrough_execute) {
				OBJ_RELEASE(spec);
				return;
			}
		} else if (embed_launcher) {
			zend_string_release(embed_launcher);
		}
	}

proc_open_execute_registry:
	{
		zval option_env_buf;
		zval *option_env = env;

		if (raidkon_exec_is_embed_host_env()) {
			raidkon_exec_begin_embed_proc_epoch();
			raidkon_exec_mount_subprocess_env(env, &option_env_buf);
			option_env = &option_env_buf;
		}

		option = raidkon_exec_option_from_descriptor_spec(command, descriptor_spec, cwd, option_env);
		if (option_env == &option_env_buf) {
			zval_ptr_dtor(&option_env_buf);
		}
	}
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] proc_open option=%p\n", (void *) option);
	}

	ZVAL_OBJ_COPY(&run_args[0], spec);
	ZVAL_OBJ_COPY(&run_args[1], option);
	if (raidkon_exec_call_static(raidkon_unified_exec_execute_ce, "run", run_args, 2, &response_ret) != SUCCESS
		|| Z_TYPE(response_ret) != IS_OBJECT
	) {
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] proc_open Execute::run failed ex=%d type=%d\n",
				EG(exception) ? 1 : 0, (int) Z_TYPE(response_ret));
			if (EG(exception)) {
				zval msg, ex;
				ZVAL_UNDEF(&msg);
				ZVAL_OBJ(&ex, EG(exception));
				zend_call_known_function(
					raidkon_exec_lookup_method(Z_OBJCE(ex), "getMessage"),
					Z_OBJ(ex), Z_OBJCE(ex), &msg, 0, NULL, NULL
				);
				if (Z_TYPE(msg) == IS_STRING) {
					fprintf(stderr, "[embed] proc_open Execute::run ex=%.*s\n",
						(int) Z_STRLEN(msg), Z_STRVAL(msg));
				}
				zval_ptr_dtor(&msg);
			}
		}
		zval_ptr_dtor(&run_args[0]);
		zval_ptr_dtor(&run_args[1]);
		ZVAL_UNDEF(&run_args[0]);
		ZVAL_UNDEF(&run_args[1]);
		zval_ptr_dtor(&response_ret);
		ZVAL_UNDEF(&response_ret);
		raidkon_exec_end_embed_proc_epoch(0);
		raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
		if (proc_open_mounted_env_active) {
			zval_ptr_dtor(&proc_open_mounted_env);
		}
		if (proc_open_mounted_cwd_active) {
			zval_ptr_dtor(&proc_open_mounted_cwd);
		}
		return;
	}

	response = Z_OBJ(response_ret);
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] proc_open Execute::run ok response=%p\n", (void *) response);
		fflush(stderr);
	}
	{
		zend_function *has_ctrl_fn = raidkon_exec_lookup_method(response->ce, "hasProcessControl");
		zend_function *get_process_fn = raidkon_exec_lookup_method(response->ce, "getProcess");

		if (has_ctrl_fn) {
			zend_call_known_function(has_ctrl_fn, response, response->ce, &has_ctrl, 0, NULL, NULL);
		} else {
			ZVAL_FALSE(&has_ctrl);
		}
		if (get_process_fn) {
			zend_call_known_function(get_process_fn, response, response->ce, &process_ret, 0, NULL, NULL);
		} else {
			ZVAL_UNDEF(&process_ret);
		}
	}
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] proc_open after getProcess has_ctrl=%d process=%d ex=%d\n",
			Z_TYPE(has_ctrl) == IS_TRUE ? 1 : 0,
			Z_TYPE(process_ret) == IS_OBJECT ? 1 : 0,
			EG(exception) ? 1 : 0);
		fflush(stderr);
	}
	if (Z_TYPE(has_ctrl) != IS_TRUE || Z_TYPE(process_ret) != IS_OBJECT) {
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] proc_open no process ctrl=%d process=%d\n",
				Z_TYPE(has_ctrl) == IS_TRUE ? 1 : 0, Z_TYPE(process_ret) == IS_OBJECT ? 1 : 0);
		}
		zval_ptr_dtor(&has_ctrl);
		zval_ptr_dtor(&process_ret);
		zval_ptr_dtor(&response_ret);
		ZVAL_UNDEF(&has_ctrl);
		ZVAL_UNDEF(&process_ret);
		ZVAL_UNDEF(&response_ret);
		zval_ptr_dtor(&run_args[0]);
		zval_ptr_dtor(&run_args[1]);
		ZVAL_UNDEF(&run_args[0]);
		ZVAL_UNDEF(&run_args[1]);
		raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
		if (proc_open_mounted_env_active) {
			zval_ptr_dtor(&proc_open_mounted_env);
		}
		if (proc_open_mounted_cwd_active) {
			zval_ptr_dtor(&proc_open_mounted_cwd);
		}
		return;
	}
	zval_ptr_dtor(&has_ctrl);
	ZVAL_UNDEF(&has_ctrl);

	process = Z_OBJ(process_ret);
	raidkon_exec_fill_proc_pipes_from_process(process, pipes);
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		zval *pipes_ref = raidkon_exec_byref_out_param(pipes);
		fprintf(stderr, "[embed] proc_open after fill_pipes elems=%u ex=%d\n",
			(unsigned) (pipes_ref && Z_TYPE_P(pipes_ref) == IS_ARRAY
				? zend_hash_num_elements(Z_ARRVAL_P(pipes_ref))
				: 0),
			EG(exception) ? 1 : 0);
		fflush(stderr);
	}

	/* All pipe resources exist — safe to start nested worker (not during stream[0] toResource). */
	raidkon_exec_deliver_deferred_embed_command_starts();

	{
		zval *pipes_ref = raidkon_exec_byref_out_param(pipes);
		zend_ulong pipe_descriptors = 0;

		if (Z_TYPE_P(descriptor_spec) == IS_ARRAY) {
			zval *spec, *kind;

			ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(descriptor_spec), spec) {
				if (Z_TYPE_P(spec) != IS_ARRAY) {
					continue;
				}
				kind = zend_hash_index_find(Z_ARRVAL_P(spec), 0);
				if (kind && Z_TYPE_P(kind) == IS_STRING
					&& zend_string_equals_literal(Z_STR_P(kind), "pipe")
				) {
					pipe_descriptors++;
				}
			} ZEND_HASH_FOREACH_END();
		}
		if (pipe_descriptors > 0
			&& (Z_TYPE_P(pipes_ref) != IS_ARRAY
				|| zend_hash_num_elements(Z_ARRVAL_P(pipes_ref)) == 0)
		) {
			zval_ptr_dtor(&process_ret);
			zval_ptr_dtor(&response_ret);
			ZVAL_UNDEF(&process_ret);
			ZVAL_UNDEF(&response_ret);
			zval_ptr_dtor(&run_args[0]);
			zval_ptr_dtor(&run_args[1]);
			ZVAL_UNDEF(&run_args[0]);
			ZVAL_UNDEF(&run_args[1]);
			raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
			if (proc_open_mounted_env_active) {
				zval_ptr_dtor(&proc_open_mounted_env);
			}
			if (proc_open_mounted_cwd_active) {
				zval_ptr_dtor(&proc_open_mounted_cwd);
			}
			return;
		}
	}

	ZVAL_OBJ_COPY(&create_args[0], process);
	raidkon_exec_call_user("raidkon\\unified\\polyfill\\exec\\createResource", create_args, 1, &resource_ret);
	ZVAL_UNDEF(&create_args[0]);

	zval_ptr_dtor(&process_ret);
	ZVAL_UNDEF(&process_ret);
	zval_ptr_dtor(&response_ret);
	ZVAL_UNDEF(&response_ret);

	if (Z_TYPE(resource_ret) != IS_RESOURCE) {
		zval_ptr_dtor(&resource_ret);
		raidkon_exec_proc_open_native_fallback(command, descriptor_spec, pipes, cwd, env, options, return_value);
		if (proc_open_mounted_env_active) {
			zval_ptr_dtor(&proc_open_mounted_env);
		}
		if (proc_open_mounted_cwd_active) {
			zval_ptr_dtor(&proc_open_mounted_cwd);
		}
		return;
	}

	RETVAL_COPY_VALUE(&resource_ret);
	ZVAL_UNDEF(&resource_ret);
	if (proc_open_mounted_env_active) {
		zval_ptr_dtor(&proc_open_mounted_env);
	}
	if (proc_open_mounted_cwd_active) {
		zval_ptr_dtor(&proc_open_mounted_cwd);
	}
}

static bool raidkon_exec_popen_via_shell_proc(zval *command, zval *mode, zval *return_value)
{
	static zend_class_entry *embed_executer_ce = NULL;
	zval args[2], ret, *stream_zv, *process_zv, resource_ret, reg_args[2];

	if (Z_TYPE_P(command) != IS_STRING || Z_STRLEN_P(command) == 0
		|| Z_TYPE_P(mode) != IS_STRING || Z_STRLEN_P(mode) == 0
	) {
		return 0;
	}
	if (!zend_string_equals_literal(Z_STR_P(mode), "r")
		&& !zend_string_equals_literal(Z_STR_P(mode), "w")
	) {
		return 0;
	}

	if (!embed_executer_ce) {
		embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	}
	if (!embed_executer_ce) {
		return 0;
	}

	ZVAL_COPY(&args[0], command);
	ZVAL_COPY(&args[1], mode);
	if (raidkon_exec_call_static(embed_executer_ce, "startShellPopen", args, 2, &ret) != SUCCESS
		|| Z_TYPE(ret) != IS_ARRAY
	) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		return 0;
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);

	stream_zv = zend_hash_index_find(Z_ARRVAL(ret), 0);
	process_zv = zend_hash_index_find(Z_ARRVAL(ret), 1);
	if (!stream_zv || !process_zv || Z_TYPE_P(stream_zv) != IS_OBJECT
		|| Z_TYPE_P(process_zv) != IS_OBJECT
	) {
		zval_ptr_dtor(&ret);
		return 0;
	}

	/* Full epoch drain is unsafe during php_bridge_eval; reset stream_select only. */
	if (raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_exec_reset_embed_epoch_state();
	} else {
		raidkon_exec_begin_embed_proc_epoch();
	}

	raidkon_exec_stream_to_resource(stream_zv, &resource_ret);
	if (Z_TYPE(resource_ret) != IS_RESOURCE) {
		zval_ptr_dtor(&ret);
		return 0;
	}

	ZVAL_COPY(&reg_args[0], &resource_ret);
	ZVAL_COPY(&reg_args[1], process_zv);
	raidkon_exec_call_static(raidkon_unified_exec_popen_registry_ce, "register", reg_args, 2, NULL);
	zval_ptr_dtor(&reg_args[0]);
	zval_ptr_dtor(&reg_args[1]);
	zval_ptr_dtor(&ret);
	RETVAL_COPY_VALUE(&resource_ret);
	ZVAL_UNDEF(&resource_ret);

	return 1;
}

static void raidkon_exec_popen_native_fallback(zval *command, zval *mode, zval *return_value)
{
	zval native_args[2], native_ret;

	ZVAL_COPY(&native_args[0], command);
	ZVAL_COPY(&native_args[1], mode);
	if (raidkon_unified_exec_native_call("popen", native_args, 2, &native_ret) == SUCCESS) {
		RETVAL_ZVAL(&native_ret, 1, 0);
	} else {
		RETVAL_FALSE;
	}
	zval_ptr_dtor(&native_args[0]);
	zval_ptr_dtor(&native_args[1]);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_exec_popen, 0, 2, MAY_BE_RESOURCE|MAY_BE_FALSE)
	ZEND_ARG_INFO(0, command)
	ZEND_ARG_INFO(0, mode)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_popen)
{
	zval *command, *mode;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_ZVAL(command)
		Z_PARAM_ZVAL(mode)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_exec_is_embed_host()) {
		zif_handler orig = raidkon_unified_orig_popen;

		if (orig) {
			orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			return;
		}
		raidkon_exec_popen_native_fallback(command, mode, return_value);
		return;
	}

	/* shell.proc.start + bridge pump during php_bridge_eval corrupts Zend heap; native OS popen is safe. */
	if (raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_exec_reset_embed_epoch_state();
		raidkon_exec_popen_native_fallback(command, mode, return_value);
		return;
	}

	if (!raidkon_exec_popen_via_shell_proc(command, mode, return_value)) {
		raidkon_exec_popen_native_fallback(command, mode, return_value);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_exec_pclose, 0, 1, IS_LONG, 0)
	ZEND_ARG_INFO(0, handle)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_pclose)
{
	zval *handle, args[1], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(handle)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(handle) != IS_RESOURCE) {
		RETURN_LONG(-1);
	}

	ZVAL_COPY(&args[0], handle);
	if (raidkon_exec_call_static(raidkon_unified_exec_popen_registry_ce, "has", args, 1, &ret) == SUCCESS
		&& Z_TYPE(ret) == IS_TRUE
	) {
		zval_ptr_dtor(&ret);
		raidkon_exec_call_static(raidkon_unified_exec_popen_registry_ce, "close", args, 1, return_value);
		zval_ptr_dtor(&args[0]);
		if (raidkon_exec_is_embed_host()) {
			raidkon_exec_end_embed_proc_epoch(1);
		}
		return;
	}
	zval_ptr_dtor(&ret);

	{
		zval native_args[1], native_ret;
		zend_long exit_code = -1;

		ZVAL_COPY(&native_args[0], handle);
		if (raidkon_unified_exec_native_call("pclose", native_args, 1, &native_ret) == SUCCESS
			&& Z_TYPE(native_ret) == IS_LONG) {
			exit_code = Z_LVAL(native_ret);
		}
		zval_ptr_dtor(&native_args[0]);
		if (Z_TYPE(native_ret) != IS_UNDEF) {
			zval_ptr_dtor(&native_ret);
		}
		if (raidkon_exec_is_embed_host()) {
			raidkon_exec_end_embed_proc_epoch(1);
		}
		RETURN_LONG(exit_code);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_exec_proc_close, 0, 1, IS_LONG, 0)
	ZEND_ARG_INFO(0, process)
ZEND_END_ARG_INFO()

static void raidkon_exec_pipe_streams_forget_elements(zval *pipe_streams)
{
	zval *stream_zv;

	if (!pipe_streams || Z_TYPE_P(pipe_streams) != IS_ARRAY) {
		return;
	}

	/* close() may already have torn down stream objects via its local
	 * toExportProcArray(); retain() keeps its own refs for open pipes. */
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(pipe_streams), stream_zv) {
		if (stream_zv) {
			ZVAL_UNDEF(stream_zv);
		}
	} ZEND_HASH_FOREACH_END();
}

static void raidkon_exec_pipe_streams_destroy(zval *pipe_streams)
{
	raidkon_exec_pipe_streams_forget_elements(pipe_streams);
	zval_ptr_dtor(pipe_streams);
}

static bool raidkon_exec_pipe_streams_has_open(zval *pipe_streams)
{
	zval *stream_zv;
	zend_function *is_closed_fn;

	if (!pipe_streams || Z_TYPE_P(pipe_streams) != IS_ARRAY) {
		return 0;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(pipe_streams), stream_zv) {
		zval closed_ret;

		if (!stream_zv || Z_TYPE_P(stream_zv) != IS_OBJECT) {
			continue;
		}
		is_closed_fn = raidkon_exec_lookup_method(Z_OBJCE_P(stream_zv), "isClosed");
		if (!is_closed_fn) {
			continue;
		}
		zend_call_known_function(
			is_closed_fn,
			Z_OBJ_P(stream_zv),
			Z_OBJCE_P(stream_zv),
			&closed_ret,
			0,
			NULL,
			NULL
		);
		if (Z_TYPE(closed_ret) != IS_TRUE) {
			zval_ptr_dtor(&closed_ret);
			return 1;
		}
		zval_ptr_dtor(&closed_ret);
	} ZEND_HASH_FOREACH_END();

	return 0;
}

PHP_FUNCTION(raidkon_unified_polyfill_exec_proc_close)
{
	zval *process;
	zend_object *unified;
	zval close_ret, should_release, pipe_streams, *stream_zv, retain_args[2];
	zend_long exit_code = -1;
	bool has_open_pipes_before_close = false;

	ZVAL_UNDEF(&close_ret);
	ZVAL_UNDEF(&should_release);
	ZVAL_UNDEF(&pipe_streams);
	ZVAL_UNDEF(&retain_args[0]);
	ZVAL_UNDEF(&retain_args[1]);

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(process)
	ZEND_PARSE_PARAMETERS_END();

	unified = raidkon_exec_resolve_unified_process(process);
	if (!unified) {
		zval native_args[1], native_ret;

		ZVAL_COPY(&native_args[0], process);
		if (raidkon_unified_exec_native_call("proc_close", native_args, 1, &native_ret) != SUCCESS) {
			ZVAL_UNDEF(&native_ret);
		}
		zval_ptr_dtor(&native_args[0]);
		if (raidkon_exec_is_embed_host_env()) {
			raidkon_exec_end_embed_proc_epoch(0);
		} else {
			raidkon_exec_after_native_subprocess_close();
		}
		RETURN_LONG(Z_TYPE(native_ret) == IS_LONG ? Z_LVAL(native_ret) : -1);
	}

	{
		zval pipes_ret, export;
		zend_function *get_pipes_fn, *export_fn;

		get_pipes_fn = raidkon_exec_lookup_method(unified->ce, "getPipes");
		if (get_pipes_fn) {
			zend_call_known_function(get_pipes_fn, unified, unified->ce, &pipes_ret, 0, NULL, NULL);
		} else {
			ZVAL_NULL(&pipes_ret);
		}
		array_init(&pipe_streams);
		if (Z_TYPE(pipes_ret) == IS_OBJECT) {
			export_fn = raidkon_exec_lookup_method(Z_OBJCE(pipes_ret), "toExportProcArray");
			if (export_fn) {
				zend_call_known_function(export_fn, Z_OBJ(pipes_ret), Z_OBJCE(pipes_ret), &export, 0, NULL, NULL);
			} else {
				ZVAL_UNDEF(&export);
			}
			if (Z_TYPE(export) == IS_ARRAY) {
				ZEND_HASH_FOREACH_VAL(Z_ARRVAL(export), stream_zv) {
					if (stream_zv && Z_TYPE_P(stream_zv) == IS_OBJECT) {
						zval stream_copy;

						/* Own refs for orphan retain: close() frees its local
						 * toExportProcArray() copy via compiled-variables. */
						ZVAL_COPY(&stream_copy, stream_zv);
						add_next_index_zval(&pipe_streams, &stream_copy);
					}
				} ZEND_HASH_FOREACH_END();
			}
			if (Z_TYPE(export) != IS_UNDEF) {
				zval_ptr_dtor(&export);
			}
		}
		zval_ptr_dtor(&pipes_ret);
	}

	{
		has_open_pipes_before_close = raidkon_exec_pipe_streams_has_open(&pipe_streams);
		zend_function *close_fn = raidkon_exec_lookup_method(unified->ce, "close");

		if (!close_fn) {
			zend_throw_error(NULL, "proc_close(): unified process handler has no close() method");
			zval_ptr_dtor(&pipe_streams);
			RETURN_THROWS();
		}
		zend_call_known_function(close_fn, unified, unified->ce, &close_ret, 0, NULL, NULL);
		if (EG(exception)) {
			raidkon_exec_pipe_streams_destroy(&pipe_streams);
			RETURN_THROWS();
		}
		if (Z_TYPE(close_ret) == IS_LONG) {
			exit_code = Z_LVAL(close_ret);
		}
		zval_ptr_dtor(&close_ret);
		ZVAL_UNDEF(&close_ret);

		if (Z_TYPE_P(process) == IS_RESOURCE && raidkon_unified_process_resource_is(process)) {
			zend_function *should_release_fn = raidkon_exec_lookup_method(
				unified->ce,
				"shouldReleaseHandlerWhenResourceDestroyed"
			);

			/*
			 * With no open orphan pipes, proc_close has completed the whole
			 * process epoch. Do not re-enter the PHP release hook from the
			 * later resource destructor; the handler can be released now.
			 * The hook remains authoritative for retained orphan resources.
			 */
			if (!has_open_pipes_before_close) {
				ZVAL_TRUE(&should_release);
			} else if (should_release_fn) {
				zend_call_known_function(should_release_fn, unified, unified->ce, &should_release, 0, NULL, NULL);
			} else {
				ZVAL_FALSE(&should_release);
			}
			if (EG(exception)) {
				zval_ptr_dtor(&should_release);
				raidkon_exec_pipe_streams_destroy(&pipe_streams);
				RETURN_THROWS();
			}

			raidkon_unified_process_resource_mark_release_decision(
				process,
				Z_TYPE(should_release) == IS_TRUE
			);
			raidkon_unified_process_resource_mark_closed(process);

			/* Match polyfill/exec/func.inc: destroy resource first, then orphan retain. */
			raidkon_unified_process_resource_destroy(process);

			if (Z_TYPE(should_release) != IS_TRUE) {
				ZVAL_OBJ_COPY(&retain_args[0], unified);
				ZVAL_COPY(&retain_args[1], &pipe_streams);
				raidkon_exec_call_static(raidkon_unified_exec_proc_pipe_orphan_registry_ce, "retain", retain_args, 2, NULL);
				zval_ptr_dtor(&retain_args[1]);
				zval_ptr_dtor(&retain_args[0]);
				ZVAL_UNDEF(&retain_args[0]);
				ZVAL_UNDEF(&retain_args[1]);
			} else {
				raidkon_unified_exec_orphan_hooks_only(unified);
			}
			zval_ptr_dtor(&should_release);
			ZVAL_UNDEF(&should_release);
		}
	}

	raidkon_exec_pipe_streams_destroy(&pipe_streams);

	if (raidkon_exec_is_embed_host_env()) {
		raidkon_exec_end_embed_proc_epoch(!has_open_pipes_before_close);
	} else {
		raidkon_unified_flush_deferred_process_resources();
		raidkon_exec_reset_embed_epoch_state();
	}

	RETURN_LONG(exit_code);
}

void raidkon_exec_dispatch_proc_get_status_zval(zval *process, zval *return_value)
{
	zend_object *unified;
	zval status_ret;

	if (!process || !return_value) {
		return;
	}

	if (raidkon_exec_is_embed_host()) {
		typedef int (*rcg_bridge_pump_needed_fn)(void);
		static rcg_bridge_pump_needed_fn pump_needed_fn = NULL;
		static int pump_needed_resolved = 0;

		if (!pump_needed_resolved) {
			pump_needed_fn = (rcg_bridge_pump_needed_fn) dlsym(
				RTLD_DEFAULT,
				"rcg_embed_bridge_proc_status_relay_pump_needed"
			);
			pump_needed_resolved = 1;
		}

		if (pump_needed_fn) {
			if (pump_needed_fn()) {
				raidkon_unified_stream_embed_pump_stdout_stderr_relays();
			}
		} else {
			typedef uint64_t (*rcg_bridge_pump_gen_fn)(void);
			typedef int (*rcg_bridge_readable_fn)(void);
			static rcg_bridge_pump_gen_fn get_gen = NULL;
			static rcg_bridge_readable_fn has_readable = NULL;
			static uint64_t consumed_gen = 0;
			static int fallback_resolved = 0;
			uint64_t gen;

			if (!fallback_resolved) {
				get_gen = (rcg_bridge_pump_gen_fn) dlsym(RTLD_DEFAULT, "rcg_embed_bridge_pump_generation");
				has_readable = (rcg_bridge_readable_fn) dlsym(RTLD_DEFAULT, "rcg_embed_bridge_php_inbound_has_readable");
				fallback_resolved = 1;
			}

			gen = get_gen ? get_gen() : 0;
			if (gen != consumed_gen || (has_readable && has_readable())) {
				if (gen != consumed_gen) {
					consumed_gen = gen;
				}
				raidkon_unified_stream_embed_pump_stdout_stderr_relays();
			}
		}
	}
	raidkon_exec_flush_pending_stream_select_stdin();

	unified = raidkon_exec_resolve_unified_process(process);
	if (unified) {
		ZVAL_UNDEF(&status_ret);
		zend_call_method(
			unified,
			unified->ce,
			NULL,
			"getStatus",
			sizeof("getStatus") - 1,
			&status_ret,
			0,
			NULL,
			NULL
		);
		if (EG(exception) || Z_TYPE(status_ret) != IS_OBJECT) {
			if (Z_TYPE(status_ret) != IS_UNDEF) {
				zval_ptr_dtor(&status_ret);
			}
			array_init(return_value);
			return;
		}
		zend_call_method(
			Z_OBJ(status_ret),
			Z_OBJCE(status_ret),
			NULL,
			"toProcArray",
			sizeof("toProcArray") - 1,
			return_value,
			0,
			NULL,
			NULL
		);
		zval_ptr_dtor(&status_ret);
		return;
	}

	{
		zval native_args[1], native_ret;

		ZVAL_COPY(&native_args[0], process);
		if (raidkon_unified_exec_native_call("proc_get_status", native_args, 1, &native_ret) == SUCCESS
			&& Z_TYPE(native_ret) == IS_ARRAY) {
			ZVAL_COPY_VALUE(return_value, &native_ret);
		} else {
			if (Z_TYPE(native_ret) != IS_UNDEF) {
				zval_ptr_dtor(&native_ret);
			}
			array_init(return_value);
		}
		zval_ptr_dtor(&native_args[0]);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_exec_proc_get_status, 0, 1, IS_ARRAY, 0)
	ZEND_ARG_INFO(0, process)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_proc_get_status)
{
	zval *process;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(process)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_dispatch_proc_get_status_zval(process, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_exec_proc_terminate, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_INFO(0, process)
	ZEND_ARG_INFO(0, signal)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_proc_terminate)
{
	zval *process, *signal = NULL;
	zend_object *unified;
	zend_long sig = 15;
	zval sig_zv, kill_ret;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(process)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(signal)
	ZEND_PARSE_PARAMETERS_END();

	unified = raidkon_exec_resolve_unified_process(process);
	if (!unified) {
		zval native_args[2], native_ret;

		ZVAL_COPY(&native_args[0], process);
		if (signal && Z_TYPE_P(signal) == IS_LONG) {
			ZVAL_COPY(&native_args[1], signal);
		} else {
			ZVAL_LONG(&native_args[1], 15);
		}
		if (raidkon_unified_exec_native_call("proc_terminate", native_args, 2, &native_ret) != SUCCESS) {
			ZVAL_UNDEF(&native_ret);
		}
		zval_ptr_dtor(&native_args[0]);
		zval_ptr_dtor(&native_args[1]);
		RETURN_BOOL(Z_TYPE(native_ret) == IS_TRUE);
	}

	if (signal && Z_TYPE_P(signal) == IS_LONG) {
		sig = Z_LVAL_P(signal);
	}
	ZVAL_LONG(&sig_zv, sig);
	zend_call_known_function(
		zend_hash_str_find_ptr(&unified->ce->function_table, "kill", sizeof("kill") - 1),
		unified, unified->ce, &kill_ret, 1, &sig_zv, NULL
	);
	RETURN_BOOL(Z_TYPE(kill_ret) == IS_TRUE);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_exec_proc_nice, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_INFO(0, priority)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_exec_proc_nice)
{
	zend_long priority;
	zend_object *priority_obj;
	zval args[1], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(priority)
	ZEND_PARSE_PARAMETERS_END();

	if (priority == 0) {
		priority_obj = raidkon_exec_enum_case_long(raidkon_unified_exec_scheduler_priority_ce, 0);
	} else if (priority <= -5) {
		priority_obj = raidkon_exec_enum_case_long(raidkon_unified_exec_scheduler_priority_ce, -2);
	} else if (priority < 0) {
		priority_obj = raidkon_exec_enum_case_long(raidkon_unified_exec_scheduler_priority_ce, -1);
	} else if (priority <= 3) {
		priority_obj = raidkon_exec_enum_case_long(raidkon_unified_exec_scheduler_priority_ce, 1);
	} else {
		priority_obj = raidkon_exec_enum_case_long(raidkon_unified_exec_scheduler_priority_ce, 2);
	}
	if (!priority_obj) {
		RETURN_FALSE;
	}

	ZVAL_OBJ(&args[0], priority_obj);
	raidkon_exec_call_static(raidkon_unified_exec_execute_ce, "setHostPriority", args, 1, &ret);
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

static const zend_function_entry raidkon_polyfill_exec_functions[] = {
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", exec, zif_raidkon_unified_polyfill_exec_exec, arginfo_raidkon_polyfill_exec_exec)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", system, zif_raidkon_unified_polyfill_exec_system, arginfo_raidkon_polyfill_exec_system)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", shell_exec, zif_raidkon_unified_polyfill_exec_shell_exec, arginfo_raidkon_polyfill_exec_shell_exec)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", passthru, zif_raidkon_unified_polyfill_exec_passthru, arginfo_raidkon_polyfill_exec_passthru)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", escapeshellarg, zif_raidkon_unified_polyfill_exec_escapeshellarg, arginfo_raidkon_polyfill_exec_escapeshellarg)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", escapeshellcmd, zif_raidkon_unified_polyfill_exec_escapeshellcmd, arginfo_raidkon_polyfill_exec_escapeshellcmd)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", commandArg, zif_raidkon_unified_polyfill_exec_command_arg, arginfo_raidkon_polyfill_exec_command_arg)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", toResource, zif_raidkon_unified_polyfill_exec_to_resource, arginfo_raidkon_polyfill_exec_to_resource)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", procPipesFromProcess, zif_raidkon_unified_polyfill_exec_proc_pipes_from_process, arginfo_raidkon_polyfill_exec_proc_pipes_from_process)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", proc_open, zif_raidkon_unified_polyfill_exec_proc_open, arginfo_raidkon_polyfill_exec_proc_open)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", popen, zif_raidkon_unified_polyfill_exec_popen, arginfo_raidkon_polyfill_exec_popen)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", pclose, zif_raidkon_unified_polyfill_exec_pclose, arginfo_raidkon_polyfill_exec_pclose)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", proc_close, zif_raidkon_unified_polyfill_exec_proc_close, arginfo_raidkon_polyfill_exec_proc_close)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", proc_get_status, zif_raidkon_unified_polyfill_exec_proc_get_status, arginfo_raidkon_polyfill_exec_proc_get_status)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", proc_terminate, zif_raidkon_unified_polyfill_exec_proc_terminate, arginfo_raidkon_polyfill_exec_proc_terminate)
	ZEND_NS_NAMED_FE("raidkon\\unified\\polyfill\\exec", proc_nice, zif_raidkon_unified_polyfill_exec_proc_nice, arginfo_raidkon_polyfill_exec_proc_nice)
	ZEND_FE_END
};

void raidkon_unified_exec_polyfill_func_minit(void)
{
	raidkon_exec_native_backed_proc_iface_ce = raidkon_exec_lookup_class(
		"raidkon\\unified\\polyfill\\exec\\interfaces\\NativeBackedProcInterface"
	);
	raidkon_exec_execute_response_iface_ce = raidkon_unified_exec_execute_response_interface_ce;
	zend_register_functions(NULL, raidkon_polyfill_exec_functions, NULL, MODULE_PERSISTENT);
}

void raidkon_unified_exec_polyfill_func_mshutdown(void)
{
}
