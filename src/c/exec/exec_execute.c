#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "ext/spl/spl_exceptions.h"
#include "ext/standard/php_string.h"
#include "main/SAPI.h"
#include "exec_execute.h"
#include "exec_helpers.h"
#include "exec_models.h"
#include "exec_parser.h"
#include "exec_process.h"
#include "exec_enums.h"
#include "exec_internal.h"
#include "exec_interfaces.h"
#include "exec_polyfill_aux.h"
#include "exec_polyfill_func.h"
#include "../fs/mount_registry.h"

#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <errno.h>
#include <poll.h>
#include <unistd.h>

#define RAIDKON_EXEC_TIMEOUT_EXCEPTION "raidkon\\unified\\exceptions\\exec\\TimeoutException"
#define RAIDKON_EXEC_COMMAND_EXCEPTION "raidkon\\unified\\exceptions\\exec\\CommandException"

zend_class_entry *raidkon_unified_exec_execute_ce;
zend_class_entry *raidkon_unified_exec_registry_ce;
zend_class_entry *raidkon_unified_exec_spec_compiler_ce;

static zval raidkon_exec_registry_handlers;

static void raidkon_exec_registry_handlers_ensure(void)
{
	if (Z_TYPE(raidkon_exec_registry_handlers) == IS_UNDEF) {
		array_init(&raidkon_exec_registry_handlers);
	}
}

static double raidkon_exec_now_seconds(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);

	return (double) tv.tv_sec + (double) tv.tv_usec / 1000000.0;
}

static zend_object *raidkon_exec_option_defaults(void)
{
	zval ret;

	if (raidkon_exec_call_static(raidkon_unified_exec_option_ce, "defaults", NULL, 0, &ret) != SUCCESS
		|| Z_TYPE(ret) != IS_OBJECT
	) {
		return NULL;
	}

	return Z_OBJ(ret);
}

static zend_bool raidkon_exec_read_bool(zend_object *obj, const char *name)
{
	zval *prop = raidkon_exec_read_property(obj, name);
	return prop && Z_TYPE_P(prop) == IS_TRUE;
}

static zend_long raidkon_exec_host_priority_increment(zend_object *priority)
{
	zend_long value = 0;
	zval *priority_value;

	if (!priority) {
		return 0;
	}

	priority_value = zend_enum_fetch_case_value(priority);
	if (!priority_value || Z_TYPE_P(priority_value) != IS_LONG) {
		return 0;
	}
	value = Z_LVAL_P(priority_value);

	switch (value) {
		case -2: return 10;
		case -1: return 3;
		case 0: return 0;
		case 1: return -3;
		case 2: return -8;
		default: return 0;
	}
}

static zend_object *raidkon_exec_option_mode(zend_object *option)
{
	zval *mode = raidkon_exec_read_property(option, "mode");
	if (!mode || Z_TYPE_P(mode) != IS_OBJECT) {
		return raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);
	}
	return Z_OBJ_P(mode);
}

static zend_object *raidkon_exec_new_response(
	zend_long exit_code,
	const char *stdout_s,
	const char *stderr_s,
	zend_object *process,
	zend_object *mode
)
{
	zval args[5], obj;
	zend_function *ctor;

	ZVAL_LONG(&args[0], exit_code);
	ZVAL_STRING(&args[1], stdout_s ? stdout_s : "");
	ZVAL_STRING(&args[2], stderr_s ? stderr_s : "");
	if (process) {
		ZVAL_OBJ_COPY(&args[3], process);
	} else {
		ZVAL_NULL(&args[3]);
	}
	if (mode) {
		ZVAL_OBJ_COPY(&args[4], mode);
	} else {
		ZVAL_NULL(&args[4]);
	}

	object_init_ex(&obj, raidkon_unified_exec_execute_response_ce);
	ctor = raidkon_unified_exec_execute_response_ce->constructor;
	if (ctor) {
		zend_call_known_function(ctor, Z_OBJ(obj), raidkon_unified_exec_execute_response_ce, NULL, 5, args, NULL);
	}
	for (int i = 0; i < 5; i++) {
		zval_ptr_dtor(&args[i]);
	}

	{
		zend_object *result = Z_OBJ(obj);

		GC_ADDREF(result);
		return result;
	}
}

static zend_string *raidkon_exec_build_shell(zend_object *spec, zend_object *option)
{
	zval *shell = raidkon_exec_read_property(spec, "shell");

	if (!shell || Z_TYPE_P(shell) != IS_STRING) {
		return ZSTR_EMPTY_ALLOC();
	}

	if (raidkon_exec_read_bool(option, "captureStderr")
		&& !raidkon_exec_read_bool(option, "controlExecute")
		&& !raidkon_exec_read_bool(option, "stderrPrint")
	) {
		return zend_string_concat2(Z_STRVAL_P(shell), Z_STRLEN_P(shell), " 2>&1", 5);
	}

	return zend_string_copy(Z_STR_P(shell));
}

static bool raidkon_exec_status_running(zval *status_arr)
{
	zval *running_zv;

	if (!status_arr || Z_TYPE_P(status_arr) != IS_ARRAY) {
		return 0;
	}

	running_zv = zend_hash_str_find(Z_ARRVAL_P(status_arr), "running", sizeof("running") - 1);
	return running_zv && Z_TYPE_P(running_zv) == IS_TRUE;
}

static zend_long raidkon_exec_status_pid(zval *status_arr)
{
	zval *pid_zv;

	if (!status_arr || Z_TYPE_P(status_arr) != IS_ARRAY) {
		return -1;
	}

	pid_zv = zend_hash_str_find(Z_ARRVAL_P(status_arr), "pid", sizeof("pid") - 1);
	if (!pid_zv || Z_TYPE_P(pid_zv) != IS_LONG) {
		return -1;
	}

	return Z_LVAL_P(pid_zv);
}

static void raidkon_exec_wait_process(zend_object *process, zend_long timeout)
{
	double deadline = raidkon_exec_now_seconds() + (double) timeout;
	zval *handle, status_ret;
	zend_long pid;

	handle = raidkon_exec_read_property(process, "handle");
	if (!handle || Z_TYPE_P(handle) != IS_OBJECT) {
		return;
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(handle)->function_table, "procGetStatus", sizeof("procGetStatus") - 1),
		Z_OBJ_P(handle),
		Z_OBJCE_P(handle),
		&status_ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception)) {
		zval_ptr_dtor(&status_ret);
		return;
	}

	if (!raidkon_exec_status_running(&status_ret)) {
		zval_ptr_dtor(&status_ret);
		return;
	}

	pid = raidkon_exec_status_pid(&status_ret);
	zval_ptr_dtor(&status_ret);
	if (pid <= 0) {
		return;
	}

	while (1) {
		int wait_status;
		pid_t waited = waitpid((pid_t) pid, &wait_status, WNOHANG);

		if (waited == (pid_t) pid || (waited < 0 && errno == ECHILD)) {
			return;
		}

		if (raidkon_exec_now_seconds() >= deadline) {
			zval sig;
			zend_function *kill_fn = zend_hash_str_find_ptr(
				&process->ce->function_table, "kill", sizeof("kill") - 1
			);
			zend_function *close_fn = zend_hash_str_find_ptr(
				&process->ce->function_table, "close", sizeof("close") - 1
			);

			ZVAL_LONG(&sig, 15);
			/* Без проверки zend_call_known_function(NULL, …) — вызов через
			 * нулевой указатель (SIGSEGV addr=0x0 при USE_ZEND_ALLOC=0). */
			if (kill_fn) {
				zend_call_known_function(kill_fn, process, process->ce, NULL, 1, &sig, NULL);
			}
			if (close_fn) {
				zend_call_known_function(close_fn, process, process->ce, NULL, 0, NULL, NULL);
			}
			raidkon_exec_throw(RAIDKON_EXEC_TIMEOUT_EXCEPTION, "process timed out");
			return;
		}

		{
			double remaining = deadline - raidkon_exec_now_seconds();
			int timeout_ms;

			if (remaining <= 0.0) {
				continue;
			}
			timeout_ms = (int) (remaining * 1000.0);
			if (timeout_ms <= 0) {
				timeout_ms = 1;
			}
			for (;;) {
				if (poll(NULL, 0, timeout_ms) >= 0) {
					break;
				}
				if (errno != EINTR) {
					break;
				}
			}
		}
	}
}

static zend_object *raidkon_exec_run_controlled(zend_object *spec, zend_object *option)
{
	zval args[2], proxy_ret, dispatch_args[4];
	zend_object *process, *mode, *response;

	mode = raidkon_exec_option_mode(option);
	if (!raidkon_unified_exec_native_proxy_ce) {
		return raidkon_exec_new_response(1, "", "", NULL, mode);
	}

	ZVAL_OBJ(&args[0], spec);
	ZVAL_OBJ(&args[1], option);
	if (raidkon_exec_call_static(raidkon_unified_exec_native_proxy_ce, "run", args, 2, &proxy_ret) != SUCCESS
		|| Z_TYPE(proxy_ret) != IS_OBJECT
	) {
		zval_ptr_dtor(&proxy_ret);
		return raidkon_exec_new_response(1, "", "", NULL, mode);
	}

	process = Z_OBJ(proxy_ret);
	response = raidkon_exec_new_response(0, "", "", process, mode);
	{
		zval *pipes_prop = raidkon_exec_read_property(process, "pipes");

		ZVAL_OBJ_COPY(&dispatch_args[0], spec);
		ZVAL_OBJ_COPY(&dispatch_args[1], option);
		if (pipes_prop && Z_TYPE_P(pipes_prop) == IS_OBJECT) {
			ZVAL_COPY(&dispatch_args[2], pipes_prop);
		} else {
			ZVAL_NULL(&dispatch_args[2]);
		}
		ZVAL_OBJ_COPY(&dispatch_args[3], response);
		raidkon_exec_call_static(raidkon_unified_exec_registry_ce, "dispatchedCommand", dispatch_args, 4, NULL);
		zval_ptr_dtor(&dispatch_args[0]);
		zval_ptr_dtor(&dispatch_args[1]);
		zval_ptr_dtor(&dispatch_args[2]);
		zval_ptr_dtor(&dispatch_args[3]);
	}

	if (!raidkon_exec_read_bool(option, "wait")) {
		zval_ptr_dtor(&proxy_ret);
		return response;
	}

	{
		zval *timeout = raidkon_exec_read_property(option, "timeoutSeconds");
		if (timeout && Z_TYPE_P(timeout) == IS_LONG) {
			raidkon_exec_wait_process(process, Z_LVAL_P(timeout));
			if (EG(exception)) {
				zval_ptr_dtor(&proxy_ret);
				return NULL;
			}
		}
	}

	{
		zend_string *stdout_s = ZSTR_EMPTY_ALLOC();
		zend_long exit_code = 0;
		zval close_ret, pipes_ret;

		if (raidkon_exec_read_bool(option, "captureStdout")) {
			zval has_out, out_stream, read_ret, read_arg;
			zend_call_known_function(
				zend_hash_str_find_ptr(&process->ce->function_table, "getPipes", sizeof("getPipes") - 1),
				process, process->ce, &pipes_ret, 0, NULL, NULL
			);
			if (Z_TYPE(pipes_ret) == IS_OBJECT) {
				zend_call_known_function(
					zend_hash_str_find_ptr(&Z_OBJCE(pipes_ret)->function_table, "hasStdout", sizeof("hasStdout") - 1),
					Z_OBJ(pipes_ret), Z_OBJCE(pipes_ret), &has_out, 0, NULL, NULL
				);
				if (Z_TYPE(has_out) == IS_TRUE) {
					zend_call_known_function(
						zend_hash_str_find_ptr(&Z_OBJCE(pipes_ret)->function_table, "getStdout", sizeof("getStdout") - 1),
						Z_OBJ(pipes_ret), Z_OBJCE(pipes_ret), &out_stream, 0, NULL, NULL
					);
					if (Z_TYPE(out_stream) == IS_OBJECT) {
						ZVAL_LONG(&read_arg, 0);
						zend_call_known_function(
							zend_hash_str_find_ptr(&Z_OBJCE(out_stream)->function_table, "read", sizeof("read") - 1),
							Z_OBJ(out_stream), Z_OBJCE(out_stream), &read_ret, 1, &read_arg, NULL
						);
						if (Z_TYPE(read_ret) == IS_STRING) {
							zend_string_release(stdout_s);
							stdout_s = zend_string_copy(Z_STR(read_ret));
						}
						zval_ptr_dtor(&read_ret);
					}
					zval_ptr_dtor(&out_stream);
				}
				zval_ptr_dtor(&has_out);
			}
			zval_ptr_dtor(&pipes_ret);
		}

		zend_call_known_function(
			zend_hash_str_find_ptr(&process->ce->function_table, "close", sizeof("close") - 1),
			process, process->ce, &close_ret, 0, NULL, NULL
		);
		exit_code = Z_TYPE(close_ret) == IS_LONG ? Z_LVAL(close_ret) : -1;
		zval_ptr_dtor(&close_ret);
		zval_ptr_dtor(&proxy_ret);

		return raidkon_exec_new_response(exit_code, ZSTR_VAL(stdout_s), "", NULL, mode);
	}
}

static zend_object *raidkon_exec_dispatch(zend_object *spec, zend_object *option)
{
	zend_object *mode = raidkon_exec_option_mode(option);

	if (raidkon_exec_read_bool(option, "controlExecute")) {
		return raidkon_exec_run_controlled(spec, option);
	}

	{
		zend_string *shell = raidkon_exec_build_shell(spec, option);
		zend_bool stdout_print = raidkon_exec_read_bool(option, "stdoutPrint");
		zend_bool capture_stdout = raidkon_exec_read_bool(option, "captureStdout");
		zend_bool capture_stderr = raidkon_exec_read_bool(option, "captureStderr");
		zend_long exit_code = 0;
		zend_string *stdout_s = ZSTR_EMPTY_ALLOC();
		zval native_args[3], native_ret;

		(void) capture_stderr;

		if (stdout_print && !capture_stdout) {
			/* ZVAL_STR забрал бы владение, и zval_ptr_dtor ниже освободил бы
			 * строку — а shell ещё освобождается в конце ветки. С COPY
			 * владельцем остаётся сам shell, как и задумано ниже. */
			ZVAL_STR_COPY(&native_args[0], shell);
			ZVAL_LONG(&native_args[1], 0);
			raidkon_unified_exec_native_call("passthru", native_args, 2, &native_ret);
			if (Z_TYPE(native_args[1]) == IS_LONG) {
				exit_code = Z_LVAL(native_args[1]);
			}
			zval_ptr_dtor(&native_args[0]);
			zend_string_release(shell);
			return raidkon_exec_new_response(exit_code, "", "", NULL, mode);
		}

		if (capture_stdout || capture_stderr) {
			if (stdout_print) {
				ZVAL_STR_COPY(&native_args[0], shell);
				ZVAL_LONG(&native_args[1], 0);
				raidkon_unified_exec_native_call("passthru", native_args, 2, &native_ret);
				if (Z_TYPE(native_args[1]) == IS_LONG) {
					exit_code = Z_LVAL(native_args[1]);
				}
				zval_ptr_dtor(&native_args[0]);
			} else {
				zval lines, result_code, joined_zv, *lines_zv, *rc_zv;

				array_init(&lines);
				ZVAL_LONG(&result_code, 0);
				ZVAL_STR_COPY(&native_args[0], shell);
				ZVAL_COPY(&native_args[1], &lines);
				ZVAL_MAKE_REF(&native_args[1]);
				ZVAL_COPY(&native_args[2], &result_code);
				ZVAL_MAKE_REF(&native_args[2]);
				raidkon_unified_exec_native_call("exec", native_args, 3, &native_ret);
				lines_zv = Z_ISREF(native_args[1]) ? Z_REFVAL(native_args[1]) : &native_args[1];
				rc_zv = Z_ISREF(native_args[2]) ? Z_REFVAL(native_args[2]) : &native_args[2];
				if (Z_TYPE_P(rc_zv) == IS_LONG) {
					exit_code = Z_LVAL_P(rc_zv);
				}
				if (Z_TYPE_P(lines_zv) == IS_ARRAY) {
					zend_string *newline = ZSTR_INIT_LITERAL("\n", 0);
					php_implode(newline, Z_ARRVAL_P(lines_zv), &joined_zv);
					zend_string_release(newline);
					if (Z_TYPE(joined_zv) == IS_STRING) {
						zend_string_release(stdout_s);
						stdout_s = zend_string_copy(Z_STR(joined_zv));
					}
					zval_ptr_dtor(&joined_zv);
				}
				zval_ptr_dtor(&native_args[0]);
				zval_ptr_dtor(&native_args[1]);
				zval_ptr_dtor(&native_args[2]);
			}
		}

		zend_string_release(shell);
		return raidkon_exec_new_response(exit_code, ZSTR_VAL(stdout_s), "", NULL, mode);
	}
}

/* --- ExecuteRegistry --- */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_registry_register, 0, 1, IS_STRING, 0)
	ZEND_ARG_INFO(0, handler)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegistry, registerExecute)
{
	zend_object *handler;
	zval *handler_zv;
	zval entry;
	zend_string *id;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(handler_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(handler_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(handler_zv), raidkon_unified_exec_interface_registry_ce)
	) {
		zend_type_error(
			"%s(): Argument #1 ($handler) must be of type %s, %s given",
			"ExecuteRegistry::registerExecute",
			ZSTR_VAL(raidkon_unified_exec_interface_registry_ce->name),
			zend_zval_type_name(handler_zv)
		);
		RETURN_THROWS();
	}
	handler = Z_OBJ_P(handler_zv);
	GC_ADDREF(handler);

	raidkon_exec_registry_handlers_ensure();
	id = zend_strpprintf(0, "%p:%ld", (void *) handler, (zend_long) (raidkon_exec_now_seconds() * 1000000.0));
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] registerExecute handler=%s handler_obj=%p\n",
			ZSTR_VAL(handler->ce->name), (void *) handler);
	}
	array_init(&entry);
	add_assoc_str(&entry, "id", zend_string_copy(id));
	{
		zval handler_zval;
		ZVAL_OBJ(&handler_zval, handler);
		add_assoc_zval(&entry, "handler", &handler_zval);
	}
	add_next_index_zval(&raidkon_exec_registry_handlers, &entry);

	RETVAL_STR(id);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_registry_unregister, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, registration, IS_MIXED, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegistry, unregisterExecute)
{
	zval *registration;
	zend_ulong idx;
	zend_string *key;
	zval *entry;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(registration)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_exec_registry_handlers_ensure();
	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(raidkon_exec_registry_handlers), idx, key, entry) {
		zval *handler = zend_hash_str_find(Z_ARRVAL_P(entry), "handler", sizeof("handler") - 1);
		zval *id = zend_hash_str_find(Z_ARRVAL_P(entry), "id", sizeof("id") - 1);

		if (Z_TYPE_P(registration) == IS_OBJECT && handler && Z_TYPE_P(handler) == IS_OBJECT
			&& Z_OBJ_P(handler) == Z_OBJ_P(registration)
		) {
			zend_hash_index_del(Z_ARRVAL(raidkon_exec_registry_handlers), idx);
			RETURN_TRUE;
		}
		if (id && Z_TYPE_P(id) == IS_STRING && Z_TYPE_P(registration) == IS_STRING
			&& zend_string_equals(Z_STR_P(id), Z_STR_P(registration))
		) {
			zend_hash_index_del(Z_ARRVAL(raidkon_exec_registry_handlers), idx);
			RETURN_TRUE;
		}
	} ZEND_HASH_FOREACH_END();

	RETURN_FALSE;
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_registry_dispatch, 0, 2, ExecuteRegisterDispatch, 0)
	ZEND_ARG_INFO(0, spec)
	ZEND_ARG_INFO(0, option)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegistry, dispatch)
{
	zend_object *spec, *option;
	zval *spec_zv, *option_zv;
	zval *entry, prepare_args[2], result;
	zend_ulong idx;
	zend_string *key;

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] ExecuteRegistry::dispatch PHP_METHOD enter\n");
	}

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_ZVAL(spec_zv)
		Z_PARAM_ZVAL(option_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(spec_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(spec_zv), raidkon_unified_exec_spec_ce)
	) {
		zend_type_error(
			"%s(): Argument #1 ($spec) must be of type %s, %s given",
			"ExecuteRegistry::dispatch",
			ZSTR_VAL(raidkon_unified_exec_spec_ce->name),
			zend_zval_type_name(spec_zv)
		);
		RETURN_THROWS();
	}
	spec = Z_OBJ_P(spec_zv);

	if (Z_TYPE_P(option_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(option_zv), raidkon_unified_exec_option_ce)
	) {
		zend_type_error(
			"%s(): Argument #2 ($option) must be of type %s, %s given",
			"ExecuteRegistry::dispatch",
			ZSTR_VAL(raidkon_unified_exec_option_ce->name),
			zend_zval_type_name(option_zv)
		);
		RETURN_THROWS();
	}
	option = Z_OBJ_P(option_zv);

	raidkon_exec_registry_handlers_ensure();

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] ExecuteRegistry::dispatch enter handlers=%u\n",
			(unsigned) (Z_TYPE(raidkon_exec_registry_handlers) == IS_ARRAY
				? zend_hash_num_elements(Z_ARRVAL(raidkon_exec_registry_handlers))
				: 0));
	}

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(raidkon_exec_registry_handlers), idx, key, entry) {
		zval *handler;
		zend_function *prepare;

		if (!entry || Z_TYPE_P(entry) != IS_ARRAY) {
			continue;
		}
		handler = zend_hash_str_find(Z_ARRVAL_P(entry), "handler", sizeof("handler") - 1);
		if (!handler || Z_TYPE_P(handler) != IS_OBJECT) {
			continue;
		}

		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			zend_object *handler_obj = Z_OBJ_P(handler);
			fprintf(stderr, "[embed] dispatch handler_obj=%p ce=%s type=%d\n",
				(void *) handler_obj,
				handler_obj && handler_obj->ce && handler_obj->ce->name
					? ZSTR_VAL(handler_obj->ce->name) : "(null)",
				(int) Z_TYPE_P(handler));
		}

		if (!instanceof_function(Z_OBJCE_P(handler), raidkon_unified_exec_interface_registry_ce)) {
			continue;
		}

		ZVAL_OBJ(&prepare_args[0], spec);
		ZVAL_OBJ(&prepare_args[1], option);
		prepare = raidkon_exec_lookup_method(Z_OBJCE_P(handler), "prepareCommand");
		if (!prepare) {
			continue;
		}
		zend_call_known_function(prepare, Z_OBJ_P(handler), Z_OBJCE_P(handler), &result, 2, prepare_args, NULL);
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] dispatch prepare result type=%d ex=%d\n",
				(int) Z_TYPE(result), EG(exception) ? 1 : 0);
			fflush(stderr);
		}
		if (EG(exception) || Z_TYPE(result) != IS_OBJECT) {
			zval_ptr_dtor(&result);
			continue;
		}
		if (!instanceof_function(Z_OBJCE(result), raidkon_unified_exec_register_result_ce)) {
			zval_ptr_dtor(&result);
			continue;
		}

		if (raidkon_exec_read_bool(Z_OBJ(result), "captured")) {
			zval *response = raidkon_exec_read_property(Z_OBJ(result), "response");
			zval intercept_args[3];

			if (!response || Z_TYPE_P(response) != IS_OBJECT) {
				zend_throw_exception(zend_ce_exception, "ExecuteRegistry hook with captured=true must return response", 0);
				RETURN_THROWS();
			}

			ZVAL_OBJ(&intercept_args[0], spec);
			ZVAL_OBJ(&intercept_args[1], option);
			ZVAL_COPY(&intercept_args[2], response);
			raidkon_exec_call_static(raidkon_unified_exec_register_dispatch_ce, "intercepted", intercept_args, 3, return_value);
			for (int i = 0; i < 3; i++) {
				zval_ptr_dtor(&intercept_args[i]);
			}
			zval_ptr_dtor(&result);
			return;
		}

		{
			zval *new_spec = raidkon_exec_read_property(Z_OBJ(result), "spec");
			zval *new_option = raidkon_exec_read_property(Z_OBJ(result), "option");
			if (new_spec && Z_TYPE_P(new_spec) == IS_OBJECT) {
				spec = Z_OBJ_P(new_spec);
			}
			if (new_option && Z_TYPE_P(new_option) == IS_OBJECT) {
				option = Z_OBJ_P(new_option);
			}
		}
		zval_ptr_dtor(&result);
	} ZEND_HASH_FOREACH_END();

	{
		zval cont_args[2];
		ZVAL_OBJ(&cont_args[0], spec);
		ZVAL_OBJ(&cont_args[1], option);
		raidkon_exec_call_static(raidkon_unified_exec_register_dispatch_ce, "continuing", cont_args, 2, return_value);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_registry_dispatched_command, 0, 4, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 0)
	ZEND_ARG_OBJ_INFO(0, pipes, ProcessPipesInterface, 0)
	ZEND_ARG_OBJ_INFO(0, response, ExecuteResponseInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegistry, dispatchedCommand)
{
	zend_object *spec, *option, *pipes, *response;
	zval *spec_zv, *option_zv, *pipes_zv, *response_zv;
	zval *entry, args[4];
	zend_ulong idx;
	zend_string *key;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_ZVAL(spec_zv)
		Z_PARAM_ZVAL(option_zv)
		Z_PARAM_ZVAL(pipes_zv)
		Z_PARAM_ZVAL(response_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(spec_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(spec_zv), raidkon_unified_exec_spec_ce)
	) {
		zend_type_error(
			"%s(): Argument #1 ($spec) must be of type %s, %s given",
			"ExecuteRegistry::dispatchedCommand",
			ZSTR_VAL(raidkon_unified_exec_spec_ce->name),
			zend_zval_type_name(spec_zv)
		);
		RETURN_THROWS();
	}
	spec = Z_OBJ_P(spec_zv);

	if (Z_TYPE_P(option_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(option_zv), raidkon_unified_exec_option_ce)
	) {
		zend_type_error(
			"%s(): Argument #2 ($option) must be of type %s, %s given",
			"ExecuteRegistry::dispatchedCommand",
			ZSTR_VAL(raidkon_unified_exec_option_ce->name),
			zend_zval_type_name(option_zv)
		);
		RETURN_THROWS();
	}
	option = Z_OBJ_P(option_zv);

	if (Z_TYPE_P(pipes_zv) != IS_OBJECT || Z_TYPE_P(response_zv) != IS_OBJECT) {
		zend_type_error(
			"%s(): Argument #3 ($pipes) and #4 ($response) must be objects",
			"ExecuteRegistry::dispatchedCommand"
		);
		RETURN_THROWS();
	}
	pipes = Z_OBJ_P(pipes_zv);
	response = Z_OBJ_P(response_zv);

	raidkon_exec_registry_handlers_ensure();
	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(raidkon_exec_registry_handlers), idx, key, entry) {
		zval *handler = zend_hash_str_find(Z_ARRVAL_P(entry), "handler", sizeof("handler") - 1);
		zend_function *fn;

		if (!handler || Z_TYPE_P(handler) != IS_OBJECT) {
			continue;
		}

		ZVAL_OBJ(&args[0], spec);
		ZVAL_OBJ(&args[1], option);
		ZVAL_OBJ(&args[2], pipes);
		ZVAL_OBJ(&args[3], response);
		fn = raidkon_exec_lookup_method(Z_OBJCE_P(handler), "dispatchedCommand");
		if (!fn) {
			continue;
		}
		zend_call_known_function(fn, Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, 4, args, NULL);
	} ZEND_HASH_FOREACH_END();
}

static const zend_function_entry raidkon_exec_registry_methods[] = {
	PHP_ME(ExecuteRegistry, registerExecute, arginfo_raidkon_exec_registry_register, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegistry, unregisterExecute, arginfo_raidkon_exec_registry_unregister, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegistry, dispatch, arginfo_raidkon_exec_registry_dispatch, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegistry, dispatchedCommand, arginfo_raidkon_exec_registry_dispatched_command, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- ExecuteSpecCompiler --- */

static bool raidkon_exec_path_is_embed_host(const char *path)
{
	struct stat st;
	size_t len;

	if (!path || path[0] == '\0') {
		return 0;
	}
	if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
		return 0;
	}
	len = strlen(path);
	if (len >= 4 && memcmp(path + len - 4, ".php", 4) == 0) {
		return 0;
	}

	return (st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0;
}

static bool raidkon_exec_path_is_embed_phpbin(const char *path)
{
	const char *base;

	if (!path || path[0] == '\0' || !raidkon_exec_path_is_embed_host(path)) {
		return 0;
	}
	base = strrchr(path, '/');
	base = base ? base + 1 : path;

	return strcmp(base, "phpbin") == 0 || strncmp(base, "phpbin-", 7) == 0;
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

zend_bool raidkon_exec_rewrite_mount_spec_argv(zval *argv)
{
	zval *script_zv, *arg0, new_argv, *extra, z_entry;
	zend_string *launcher;
	zend_ulong idx;
	size_t mount_len;
	const char *mount;
	zend_string *internal;

	if (Z_TYPE_P(argv) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL_P(argv)) < 2) {
		return 0;
	}

	mount = raidkon_mount_registry_primary();
	mount_len = raidkon_mount_registry_primary_len();
	if (!mount || mount_len == 0) {
		return 0;
	}

	script_zv = zend_hash_index_find(Z_ARRVAL_P(argv), 1);
	if (!script_zv || Z_TYPE_P(script_zv) != IS_STRING
		|| ZSTR_LEN(Z_STR_P(script_zv)) <= mount_len + 1
		|| memcmp(ZSTR_VAL(Z_STR_P(script_zv)), mount, mount_len) != 0
		|| ZSTR_VAL(Z_STR_P(script_zv))[mount_len] != '/'
	) {
		return 0;
	}

	launcher = raidkon_exec_resolve_runner_launcher();
	if (!launcher) {
		arg0 = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
		if (arg0 && Z_TYPE_P(arg0) == IS_STRING
			&& raidkon_exec_path_is_embed_phpbin(Z_STRVAL_P(arg0))
		) {
			launcher = zend_string_copy(Z_STR_P(arg0));
		}
	}
	if (!launcher) {
		return 0;
	}

	internal = php_trim(
		zend_string_init(
			ZSTR_VAL(Z_STR_P(script_zv)) + mount_len,
			ZSTR_LEN(Z_STR_P(script_zv)) - mount_len,
			0
		),
		"/",
		1,
		1
	);
	if (!internal) {
		zend_string_release(launcher);
		return 0;
	}

	array_init(&new_argv);
	arg0 = zend_hash_index_find(Z_ARRVAL_P(argv), 0);
	if (arg0) {
		zval z0;
		ZVAL_COPY(&z0, arg0);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), 0, &z0);
	}
	{
		zval z1, z2;
		bool embed_host = raidkon_exec_path_is_embed_host(ZSTR_VAL(launcher));
		zend_long extra_offset;

		ZVAL_STR_COPY(&z1, launcher);
		ZVAL_STR_COPY(&z2, internal);
		zend_hash_index_add_new(Z_ARRVAL(new_argv), 1, &z1);
		if (embed_host) {
			ZVAL_STRING(&z_entry, "--subprocess-entry");
			zend_hash_index_add_new(Z_ARRVAL(new_argv), 2, &z_entry);
			zend_hash_index_add_new(Z_ARRVAL(new_argv), 3, &z2);
			extra_offset = 2;
		} else {
			zend_hash_index_add_new(Z_ARRVAL(new_argv), 2, &z2);
			extra_offset = 1;
		}

		ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(argv), idx, extra) {
			if (idx < 2) {
				continue;
			}
			{
				zval z_extra;
				ZVAL_COPY(&z_extra, extra);
				zend_hash_index_add_new(Z_ARRVAL(new_argv), (zend_long) (idx + extra_offset), &z_extra);
			}
		} ZEND_HASH_FOREACH_END();
	}

	zval_ptr_dtor(argv);
	ZVAL_COPY_VALUE(argv, &new_argv);
	zend_string_release(launcher);
	zend_string_release(internal);

	return 1;
}

static void raidkon_exec_analyze_part(zend_object *part, zend_bool *is_pipeline, zend_bool *is_compound)
{
	zval *parts_zv;

	if (!instanceof_function(part->ce, raidkon_unified_exec_parser_combinate_ce)) {
		*is_pipeline = 0;
		*is_compound = 0;
		return;
	}

	parts_zv = raidkon_exec_read_property(part, "parts");
	if (!parts_zv || Z_TYPE_P(parts_zv) != IS_ARRAY) {
		return;
	}

	{
		zval *child;
		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(parts_zv), child) {
			if (Z_TYPE_P(child) != IS_OBJECT) {
				continue;
			}
			if (instanceof_function(Z_OBJCE_P(child), raidkon_unified_exec_parser_operator_ce)) {
				zval *raw = raidkon_exec_read_property(Z_OBJ_P(child), "raw");
				if (raw && Z_TYPE_P(raw) == IS_STRING) {
					if (zend_string_equals_literal(Z_STR_P(raw), "|")) {
						*is_pipeline = 1;
					}
					if (zend_string_equals_literal(Z_STR_P(raw), "&&") || zend_string_equals_literal(Z_STR_P(raw), "||")) {
						*is_compound = 1;
					}
				}
				continue;
			}
			if (instanceof_function(Z_OBJCE_P(child), raidkon_unified_exec_parser_combinate_ce)) {
				zend_bool sub_pipe = 0, sub_compound = 0;
				raidkon_exec_analyze_part(Z_OBJ_P(child), &sub_pipe, &sub_compound);
				*is_pipeline = *is_pipeline || sub_pipe;
				*is_compound = *is_compound || sub_compound;
			}
		} ZEND_HASH_FOREACH_END();
	}
}

static zend_object *raidkon_exec_compile_spec(zend_string *raw, zval *direct_argv)
{
	zval parse_args[1], tree;
	zend_bool is_pipeline = 0, is_compound = 0;
	zend_string *shell;
	zval *argv_zv = NULL;
	zval spec_args[6], obj;
	zend_function *ctor;
	zend_object *direct_tree = NULL;

	if (direct_argv && Z_TYPE_P(direct_argv) == IS_ARRAY) {
		direct_tree = raidkon_exec_create_php_command_from_raw(raw);
		if (direct_tree) {
			raidkon_exec_php_command_apply_direct_argv(direct_tree, direct_argv);
		}
	}

	if (direct_tree) {
		ZVAL_OBJ(&tree, direct_tree);
	} else {
		/* ZVAL_STR не берёт владение: refcount у raw принадлежит вызывающему.
		 * С голым ZVAL_STR следующий zval_ptr_dtor освобождал raw, а ниже он
		 * ещё нужен (requiresNativeShell и spec_args) — use-after-free,
		 * в fromString поверх этого double free и zend_mm_heap corrupted. */
		ZVAL_STR_COPY(&parse_args[0], raw);
		raidkon_exec_call_static(raidkon_unified_exec_command_tree_ce, "parse", parse_args, 1, &tree);
		zval_ptr_dtor(&parse_args[0]);
		if (EG(exception)) {
			return NULL;
		}
	}

	raidkon_exec_analyze_part(Z_OBJ(tree), &is_pipeline, &is_compound);

	{
		zval requires_args[1], requires_ret, build_ret;

		ZVAL_STR_COPY(&requires_args[0], raw);
	raidkon_exec_call_static(raidkon_unified_exec_parser_command_parser_ce, "requiresNativeShell", requires_args, 1, &requires_ret);
	zval_ptr_dtor(&requires_args[0]);
	if (EG(exception)) {
		zval_ptr_dtor(&tree);
		return NULL;
	}
	if (Z_TYPE(requires_ret) == IS_TRUE) {
		shell = zend_string_copy(raw);
	} else {
		zend_call_known_function(
			zend_hash_str_find_ptr(&Z_OBJCE(tree)->function_table, "build", sizeof("build") - 1),
			Z_OBJ(tree), Z_OBJCE(tree), &build_ret, 0, NULL, NULL
		);
		shell = Z_TYPE(build_ret) == IS_STRING ? zend_string_copy(Z_STR(build_ret)) : ZSTR_EMPTY_ALLOC();
		zval_ptr_dtor(&build_ret);
	}
		zval_ptr_dtor(&requires_ret);
	}

	if (!is_pipeline && !is_compound && instanceof_function(Z_OBJCE(tree), raidkon_unified_exec_parser_command_ce)) {
		argv_zv = (direct_argv && Z_TYPE_P(direct_argv) == IS_ARRAY)
			? direct_argv
			: raidkon_exec_read_property(Z_OBJ(tree), "argv");
	}

	ZVAL_STR_COPY(&spec_args[0], raw);
	if (argv_zv && Z_TYPE_P(argv_zv) == IS_ARRAY) {
		ZVAL_COPY(&spec_args[1], argv_zv);
	} else {
		ZVAL_NULL(&spec_args[1]);
	}
	ZVAL_STR_COPY(&spec_args[2], shell);
	ZVAL_COPY(&spec_args[3], &tree);
	ZVAL_BOOL(&spec_args[4], is_pipeline);
	ZVAL_BOOL(&spec_args[5], is_compound);
	zend_string_release(shell);
	zval_ptr_dtor(&tree);

	object_init_ex(&obj, raidkon_unified_exec_spec_ce);
	ctor = raidkon_unified_exec_spec_ce->constructor;
	if (ctor) {
		zend_call_known_function(ctor, Z_OBJ(obj), raidkon_unified_exec_spec_ce, NULL, 6, spec_args, NULL);
	}
	for (int i = 0; i < 6; i++) {
		zval_ptr_dtor(&spec_args[i]);
	}

	return Z_OBJ(obj);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_spec_compiler_from_string, 0, 1, ExecuteSpec, 0)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteSpecCompiler, fromString)
{
	zend_string *raw, *trimmed;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(raw)
	ZEND_PARSE_PARAMETERS_END();

	trimmed = php_trim(raw, NULL, 0, 3);
	if (!trimmed) {
		RETURN_THROWS();
	}

	ZVAL_OBJ(return_value, raidkon_exec_compile_spec(trimmed, NULL));
	zend_string_release(trimmed);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_spec_compiler_from_argv, 0, 1, ExecuteSpec, 0)
	ZEND_ARG_TYPE_INFO(0, argv, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteSpecCompiler, fromArgv)
{
	zval *argv, argv_work, build_args[1], build_ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY(argv)
	ZEND_PARSE_PARAMETERS_END();

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] ExecuteSpecCompiler::fromArgv enter elems=%u\n",
			(unsigned) zend_hash_num_elements(Z_ARRVAL_P(argv)));
	}

	if (zend_hash_num_elements(Z_ARRVAL_P(argv)) == 0) {
		raidkon_exec_throw(RAIDKON_EXEC_COMMAND_EXCEPTION, "empty argv");
		RETURN_THROWS();
	}

	ZVAL_COPY(&argv_work, argv);
	raidkon_exec_rewrite_mount_spec_argv(&argv_work);

	ZVAL_COPY(&build_args[0], &argv_work);
	/* build_ret должен быть определён до вызова: при FAILURE
	 * raidkon_exec_call_static не пишет return_value, а следующий
	 * Z_TYPE(build_ret) читал бы мусор со стека. */
	ZVAL_UNDEF(&build_ret);
	raidkon_exec_call_static(raidkon_unified_exec_parser_command_parser_ce, "buildArgv", build_args, 1, &build_ret);
	zval_ptr_dtor(&build_args[0]);
	if (EG(exception) || Z_TYPE(build_ret) != IS_STRING) {
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] fromArgv buildArgv fail ex=%d type=%d\n",
				EG(exception) ? 1 : 0, (int) Z_TYPE(build_ret));
		}
		zval_ptr_dtor(&argv_work);
		RETURN_THROWS();
	}

	{
		zend_object *compiled = raidkon_exec_compile_spec(Z_STR(build_ret), &argv_work);
		if (!compiled || EG(exception)) {
			if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
				fprintf(stderr, "[embed] fromArgv compile_spec fail obj=%p ex=%d\n",
					(void *) compiled, EG(exception) ? 1 : 0);
			}
			zval_ptr_dtor(&build_ret);
			zval_ptr_dtor(&argv_work);
			RETURN_THROWS();
		}
		ZVAL_OBJ(return_value, compiled);
	}
	zval_ptr_dtor(&build_ret);
	zval_ptr_dtor(&argv_work);
}

static const zend_function_entry raidkon_exec_spec_compiler_methods[] = {
	PHP_ME(ExecuteSpecCompiler, fromString, arginfo_raidkon_exec_spec_compiler_from_string, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteSpecCompiler, fromArgv, arginfo_raidkon_exec_spec_compiler_from_argv, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- Execute --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, option, Option, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, __construct)
{
	zend_object *option = NULL;
	zval *option_zv = NULL;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(option_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (option_zv && Z_TYPE_P(option_zv) != IS_NULL) {
		if (Z_TYPE_P(option_zv) != IS_OBJECT
			|| !instanceof_function(Z_OBJCE_P(option_zv), raidkon_unified_exec_option_ce)
		) {
			zend_type_error(
				"%s(): Argument #1 ($option) must be of type %s, %s given",
				"Execute::__construct",
				ZSTR_VAL(raidkon_unified_exec_option_ce->name),
				zend_zval_type_name(option_zv)
			);
			RETURN_THROWS();
		}
		option = Z_OBJ_P(option_zv);
	}

	if (option) {
		ZVAL_OBJ(&tmp, option);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "option", sizeof("option") - 1, &tmp);
	zend_update_property_null(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "spec", sizeof("spec") - 1);
	zend_update_property_null(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "lastResponse", sizeof("lastResponse") - 1);
	zend_update_property_null(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "process", sizeof("process") - 1);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_of, 0, 2, Execute, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, of)
{
	zend_object *spec_in, *spec, *option = NULL;
	zval *spec_zv, *option_zv = NULL;
	zval args[1], obj, set_args[1];

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(spec_zv)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(option_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(spec_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(spec_zv), raidkon_unified_exec_spec_ce)
	) {
		zend_type_error(
			"%s(): Argument #1 ($spec) must be of type %s, %s given",
			"Execute::of",
			ZSTR_VAL(raidkon_unified_exec_spec_ce->name),
			zend_zval_type_name(spec_zv)
		);
		RETURN_THROWS();
	}
	spec_in = Z_OBJ_P(spec_zv);
	spec = spec_in;
	if (option_zv && Z_TYPE_P(option_zv) == IS_OBJECT) {
		if (!instanceof_function(Z_OBJCE_P(option_zv), raidkon_unified_exec_option_ce)) {
			zend_type_error(
				"%s(): Argument #2 ($option) must be of type %s, %s given",
				"Execute::of",
				ZSTR_VAL(raidkon_unified_exec_option_ce->name),
				ZSTR_VAL(Z_OBJCE_P(option_zv)->name)
			);
			RETURN_THROWS();
		}
		option = Z_OBJ_P(option_zv);
	}

	if (option) {
		ZVAL_OBJ(&args[0], option);
	} else {
		ZVAL_NULL(&args[0]);
	}
	object_init_ex(&obj, raidkon_unified_exec_execute_ce);
	if (raidkon_unified_exec_execute_ce->constructor) {
		zend_call_known_function(raidkon_unified_exec_execute_ce->constructor, Z_OBJ(obj), raidkon_unified_exec_execute_ce, NULL, 1, args, NULL);
	}
	ZVAL_OBJ(&set_args[0], spec);
	{
		zend_function *set_spec = raidkon_exec_lookup_method(raidkon_unified_exec_execute_ce, "setSpec");
		if (set_spec) {
			zend_call_known_function(set_spec, Z_OBJ(obj), raidkon_unified_exec_execute_ce, NULL, 1, set_args, NULL);
		}
	}
	RETURN_OBJ(Z_OBJ(obj));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_with, 0, 1, Execute, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, with)
{
	zend_object *option = NULL;
	zval *option_zv = NULL;
	zval args[1];

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(option_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (option_zv && Z_TYPE_P(option_zv) != IS_NULL) {
		if (Z_TYPE_P(option_zv) != IS_OBJECT
			|| !instanceof_function(Z_OBJCE_P(option_zv), raidkon_unified_exec_option_ce)
		) {
			zend_type_error(
				"%s(): Argument #1 ($option) must be of type %s, %s given",
				"Execute::with",
				ZSTR_VAL(raidkon_unified_exec_option_ce->name),
				zend_zval_type_name(option_zv)
			);
			RETURN_THROWS();
		}
		option = Z_OBJ_P(option_zv);
	}

	if (option) {
		ZVAL_OBJ(&args[0], option);
	} else {
		ZVAL_NULL(&args[0]);
	}
	object_init_ex(return_value, raidkon_unified_exec_execute_ce);
	if (raidkon_unified_exec_execute_ce->constructor) {
		zend_call_known_function(raidkon_unified_exec_execute_ce->constructor, Z_OBJ_P(return_value), raidkon_unified_exec_execute_ce, NULL, 1, args, NULL);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_run, 0, 2, ExecuteResponseInterface, 0)
	ZEND_ARG_INFO(0, spec)
	ZEND_ARG_INFO(0, option)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, run)
{
	zend_object *spec_in, *spec, *option = NULL;
	zval *spec_zv, *option_zv = NULL;
	zval of_args[2], execute_ret;

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::run enter\n");
	}

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(spec_zv)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(option_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(spec_zv) != IS_OBJECT) {
		zend_type_error(
			"%s(): Argument #1 ($spec) must be of type %s, %s given",
			"Execute::run",
			ZSTR_VAL(raidkon_unified_exec_spec_ce->name),
			zend_zval_type_name(spec_zv)
		);
		RETURN_THROWS();
	}
	spec_in = Z_OBJ_P(spec_zv);
	if (option_zv && Z_TYPE_P(option_zv) == IS_OBJECT) {
		option = Z_OBJ_P(option_zv);
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::run parsed spec=%s option=%s\n",
			spec_in->ce->name->val, option ? option->ce->name->val : "(null)");
	}

	if (!instanceof_function(spec_in->ce, raidkon_unified_exec_spec_ce)) {
		zend_type_error(
			"%s(): Argument #1 ($spec) must be of type %s, %s given",
			ZSTR_VAL(Z_OBJCE_P(ZEND_THIS)->name),
			ZSTR_VAL(raidkon_unified_exec_spec_ce->name),
			ZSTR_VAL(spec_in->ce->name)
		);
		RETURN_THROWS();
	}
	spec = spec_in;

	if (option && !instanceof_function(option->ce, raidkon_unified_exec_option_ce)) {
		zend_type_error(
			"%s(): Argument #2 ($option) must be of type %s, %s given",
			"Execute::run",
			ZSTR_VAL(raidkon_unified_exec_option_ce->name),
			ZSTR_VAL(option->ce->name)
		);
		RETURN_THROWS();
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::run instanceof ok\n");
	}

	if (option) {
		ZVAL_OBJ(&of_args[0], spec);
		ZVAL_OBJ(&of_args[1], option);
	} else {
		ZVAL_OBJ(&of_args[0], spec);
		ZVAL_NULL(&of_args[1]);
	}
	/* execute_ret определяем до вызова: при FAILURE callee его не пишет, а
	 * ниже Z_OBJCE(execute_ret) разыменовывал бы мусор со стека. */
	ZVAL_UNDEF(&execute_ret);
	raidkon_exec_call_static(raidkon_unified_exec_execute_ce, "of", of_args, option ? 2 : 1, &execute_ret);
	if (EG(exception)) {
		if (Z_TYPE(execute_ret) != IS_UNDEF) {
			zval_ptr_dtor(&execute_ret);
		}
		RETURN_THROWS();
	}
	if (Z_TYPE(execute_ret) != IS_OBJECT) {
		if (Z_TYPE(execute_ret) != IS_UNDEF) {
			zval_ptr_dtor(&execute_ret);
		}
		RETURN_NULL();
	}
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::run of ok type=%d\n", (int) Z_TYPE(execute_ret));
	}
	zend_call_known_function(
		raidkon_exec_lookup_method(Z_OBJCE(execute_ret), "execute"),
		Z_OBJ(execute_ret), Z_OBJCE(execute_ret), return_value, 0, NULL, NULL
	);
	zval_ptr_dtor(&execute_ret);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_set_host_priority, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, priority, SchedulerPriority, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, setHostPriority)
{
	zend_object *priority;
	zend_long increment;
	zval native_args[1], native_ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS(priority, raidkon_unified_exec_scheduler_priority_ce)
	ZEND_PARSE_PARAMETERS_END();

	{
		zval *priority_value = zend_enum_fetch_case_value(priority);

		if (!priority_value || Z_TYPE_P(priority_value) != IS_LONG) {
			RETURN_FALSE;
		}
		increment = Z_LVAL_P(priority_value);
	}
	switch (increment) {
		case -2: increment = 10; break;
		case -1: increment = 3; break;
		case 0: increment = 0; break;
		case 1: increment = -3; break;
		case 2: increment = -8; break;
		default: increment = 0; break;
	}
	if (increment == 0) {
		RETURN_TRUE;
	}

	ZVAL_LONG(&native_args[0], increment);
	raidkon_unified_exec_native_call("proc_nice", native_args, 1, &native_ret);
	RETURN_BOOL(Z_TYPE(native_ret) == IS_TRUE);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_set_spec, 0, 1, Execute, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, setSpec)
{
	zval *spec_zv;
	zend_object *spec;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(spec_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(spec_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(spec_zv), raidkon_unified_exec_spec_ce)
	) {
		zend_type_error(
			"%s(): Argument #1 ($spec) must be of type %s, %s given",
			"Execute::setSpec",
			ZSTR_VAL(raidkon_unified_exec_spec_ce->name),
			zend_zval_type_name(spec_zv)
		);
		RETURN_THROWS();
	}
	spec = Z_OBJ_P(spec_zv);

	ZVAL_COPY(&tmp, spec_zv);
	zend_update_property(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "spec", sizeof("spec") - 1, &tmp);
	zval_ptr_dtor(&tmp);
	RETURN_OBJ_COPY(Z_OBJ_P(ZEND_THIS));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_get_spec, 0, 0, ExecuteSpec, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, getSpec)
{
	zval *spec = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "spec");
	if (!spec || Z_TYPE_P(spec) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_COPY(spec);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_execute, 0, 0, ExecuteResponseInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, execute)
{
	zval *option_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "option");
	zval *spec_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "spec");
	zend_object *option, *spec;
	zval dispatch_args[2], hook, response_zv, *response, *process_zv;
	zend_object *response_obj, *process_obj = NULL;

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::execute enter spec_zv=%p type=%d\n",
			(void *) spec_zv, spec_zv ? (int) Z_TYPE_P(spec_zv) : -1);
		fflush(stderr);
	}

	if (!spec_zv || Z_TYPE_P(spec_zv) != IS_OBJECT) {
			zend_throw_exception(zend_ce_exception, "spec not set", 0);
		RETURN_THROWS();
	}
	spec = Z_OBJ_P(spec_zv);

	if (option_zv && Z_TYPE_P(option_zv) == IS_OBJECT) {
		option = Z_OBJ_P(option_zv);
	} else {
		option = raidkon_exec_option_defaults();
		if (!option) {
			RETURN_THROWS();
		}
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::execute spec_ptr=%p option_ptr=%p\n",
			(void *) spec, (void *) option);
		fflush(stderr);
		raidkon_exec_registry_handlers_ensure();
		fprintf(stderr, "[embed] Execute::execute dispatch handlers=%u\n",
			(unsigned) (Z_TYPE(raidkon_exec_registry_handlers) == IS_ARRAY
				? zend_hash_num_elements(Z_ARRVAL(raidkon_exec_registry_handlers))
				: 0));
		fflush(stderr);
	}

	ZVAL_OBJ(&dispatch_args[0], spec);
	ZVAL_OBJ(&dispatch_args[1], option);
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::execute before registry dispatch ce=%p\n",
			(void *) raidkon_unified_exec_registry_ce);
	}
	raidkon_exec_call_static(raidkon_unified_exec_registry_ce, "dispatch", dispatch_args, 2, &hook);
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::execute hook type=%d ex=%d\n",
			(int) Z_TYPE(hook), EG(exception) ? 1 : 0);
		fflush(stderr);
	}
	if (EG(exception)) {
		RETURN_THROWS();
	}

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] Execute::execute captured=%d\n",
			(int) raidkon_exec_read_bool(Z_OBJ(hook), "captured"));
		fflush(stderr);
	}

	if (raidkon_exec_read_bool(Z_OBJ(hook), "captured")) {
		response = raidkon_exec_read_property(Z_OBJ(hook), "response");
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] Execute::execute response type=%d ex=%d\n",
				response ? (int) Z_TYPE_P(response) : -1, EG(exception) ? 1 : 0);
			fflush(stderr);
		}
		if (!response || Z_TYPE_P(response) != IS_OBJECT) {
			RETURN_THROWS();
		}
		response_obj = Z_OBJ_P(response);
		ZVAL_COPY(&response_zv, response);
		zend_update_property(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "lastResponse", sizeof("lastResponse") - 1, &response_zv);

		process_zv = raidkon_exec_read_property(response_obj, "process");
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] Execute::execute process type=%d control=%d ex=%d\n",
				process_zv ? (int) Z_TYPE_P(process_zv) : -1,
				(int) raidkon_exec_read_bool(option, "controlExecute"),
				EG(exception) ? 1 : 0);
			fflush(stderr);
		}
		if (process_zv && Z_TYPE_P(process_zv) == IS_OBJECT) {
			zend_update_property(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "process", sizeof("process") - 1, process_zv);
			if (raidkon_exec_read_bool(option, "controlExecute")) {
				zval pipes_ret, disp_args[4];
				zend_function *get_pipes = raidkon_exec_lookup_method(Z_OBJCE_P(process_zv), "getPipes");

				if (get_pipes) {
					zend_call_known_function(
						get_pipes,
						Z_OBJ_P(process_zv), Z_OBJCE_P(process_zv), &pipes_ret, 0, NULL, NULL
					);
				} else {
					ZVAL_UNDEF(&pipes_ret);
				}
				if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
					fprintf(stderr, "[embed] Execute::execute getPipes type=%d ex=%d fn=%p\n",
						(int) Z_TYPE(pipes_ret), EG(exception) ? 1 : 0, (void *) get_pipes);
					fflush(stderr);
				}
				if (Z_TYPE(pipes_ret) == IS_OBJECT) {
					ZVAL_OBJ(&disp_args[0], spec);
					ZVAL_OBJ(&disp_args[1], option);
					ZVAL_COPY(&disp_args[2], &pipes_ret);
					ZVAL_COPY(&disp_args[3], &response_zv);
					raidkon_exec_call_static(raidkon_unified_exec_registry_ce, "dispatchedCommand", disp_args, 4, NULL);
					if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
						fprintf(stderr, "[embed] Execute::execute dispatchedCommand done ex=%d\n",
							EG(exception) ? 1 : 0);
						if (EG(exception)) {
							zval msg, ex;
							zend_function *get_message;

							ZVAL_OBJ(&ex, EG(exception));
							get_message = raidkon_exec_lookup_method(Z_OBJCE(ex), "getMessage");
							if (get_message) {
								zend_call_known_function(
									get_message,
									Z_OBJ(ex), Z_OBJCE(ex), &msg, 0, NULL, NULL
								);
								if (Z_TYPE(msg) == IS_STRING) {
									fprintf(stderr, "[embed] Execute::execute dispatchedCommand error=%.*s\n",
										(int) Z_STRLEN(msg), Z_STRVAL(msg));
								}
								zval_ptr_dtor(&msg);
							}
						}
						fflush(stderr);
					}
					for (int i = 0; i < 4; i++) {
						zval_ptr_dtor(&disp_args[i]);
					}
					if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
						fprintf(stderr, "[embed] Execute::execute after disp_args dtor ex=%d\n",
							EG(exception) ? 1 : 0);
						fflush(stderr);
					}
					if (Z_TYPE(pipes_ret) != IS_UNDEF) {
						zval_ptr_dtor(&pipes_ret);
					}
					if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
						fprintf(stderr, "[embed] Execute::execute after pipes_ret dtor ex=%d\n",
							EG(exception) ? 1 : 0);
						fflush(stderr);
					}
					if (EG(exception)) {
						zval_ptr_dtor(&hook);
						zval_ptr_dtor(&response_zv);
						RETURN_THROWS();
					}
				} else if (Z_TYPE(pipes_ret) != IS_UNDEF) {
					zval_ptr_dtor(&pipes_ret);
				}
			}
		}
		zval_ptr_dtor(&hook);
		RETURN_OBJ(response_obj);
	}

	{
		zval *hook_spec = raidkon_exec_read_property(Z_OBJ(hook), "spec");
		zval *hook_option = raidkon_exec_read_property(Z_OBJ(hook), "option");
		if (hook_spec && Z_TYPE_P(hook_spec) == IS_OBJECT) {
			spec = Z_OBJ_P(hook_spec);
		}
		if (hook_option && Z_TYPE_P(hook_option) == IS_OBJECT) {
			option = Z_OBJ_P(hook_option);
		}
	}

	response_obj = raidkon_exec_dispatch(spec, option);
	if (!response_obj || EG(exception)) {
		zval_ptr_dtor(&hook);
		RETURN_THROWS();
	}

	ZVAL_OBJ(&response_zv, response_obj);
	zend_update_property(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "lastResponse", sizeof("lastResponse") - 1, &response_zv);
	process_zv = raidkon_exec_read_property(response_obj, "process");
	if (process_zv && Z_TYPE_P(process_zv) == IS_OBJECT) {
		zend_update_property(raidkon_unified_exec_execute_ce, Z_OBJ_P(ZEND_THIS), "process", sizeof("process") - 1, process_zv);
	}
	zval_ptr_dtor(&hook);
	RETURN_OBJ(response_obj);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_get_last_response, 0, 0, ExecuteResponseInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, getLastResponse)
{
	zval *response = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "lastResponse");
	if (!response || Z_TYPE_P(response) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_COPY(response);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_get_process, 0, 0, ExecuteProcessInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Execute, getProcess)
{
	zval *process = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "process");
	if (!process || Z_TYPE_P(process) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_COPY(process);
}

static const zend_function_entry raidkon_exec_execute_methods[] = {
	PHP_ME(Execute, __construct, arginfo_raidkon_exec_execute_construct, ZEND_ACC_PUBLIC)
	PHP_ME(Execute, of, arginfo_raidkon_exec_execute_of, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Execute, with, arginfo_raidkon_exec_execute_with, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Execute, run, arginfo_raidkon_exec_execute_run, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Execute, setHostPriority, arginfo_raidkon_exec_execute_set_host_priority, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Execute, setSpec, arginfo_raidkon_exec_execute_set_spec, ZEND_ACC_PUBLIC)
	PHP_ME(Execute, getSpec, arginfo_raidkon_exec_execute_get_spec, ZEND_ACC_PUBLIC)
	PHP_ME(Execute, execute, arginfo_raidkon_exec_execute_execute, ZEND_ACC_PUBLIC)
	PHP_ME(Execute, getLastResponse, arginfo_raidkon_exec_execute_get_last_response, ZEND_ACC_PUBLIC)
	PHP_ME(Execute, getProcess, arginfo_raidkon_exec_execute_get_process, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_exec_execute_minit(void)
{
	ZVAL_UNDEF(&raidkon_exec_registry_handlers);

	raidkon_unified_exec_registry_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteRegistry",
		raidkon_exec_registry_methods
	);

	raidkon_unified_exec_spec_compiler_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteSpecCompiler",
		raidkon_exec_spec_compiler_methods
	);

	raidkon_unified_exec_execute_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\Execute",
		raidkon_exec_execute_methods
	);

	/* Свойства объявляются явно. Без этого zend_update_property создавал
	 * dynamic property, и PHP 8.4 на каждое такое присваивание выдавал
	 * deprecation «Creation of dynamic property …». В прогоне monolog это
	 * давало 48 лишних deprecation из 53, а тест, перехватывающий error
	 * handler, получал их как записи в лог
	 * (ErrorHandlerTest::testHandleError: «2 записи вместо 1»). */
	if (raidkon_unified_exec_execute_ce) {
		zend_declare_property_null(raidkon_unified_exec_execute_ce, "spec", sizeof("spec") - 1, ZEND_ACC_PUBLIC);
		zend_declare_property_null(raidkon_unified_exec_execute_ce, "option", sizeof("option") - 1, ZEND_ACC_PUBLIC);
		zend_declare_property_null(raidkon_unified_exec_execute_ce, "process", sizeof("process") - 1, ZEND_ACC_PUBLIC);
		zend_declare_property_null(raidkon_unified_exec_execute_ce, "lastResponse", sizeof("lastResponse") - 1, ZEND_ACC_PUBLIC);
	}
}

void raidkon_unified_exec_execute_rshutdown(void)
{
	/* Embed SAPI runs multiple zend_eval_string jobs per php_request_startup; keep
	 * ExecuteRegistry handlers registered during bootstrap for later proc_open. */
	if (sapi_module.name && strcmp(sapi_module.name, "cli") == 0) {
		return;
	}

	if (Z_TYPE(raidkon_exec_registry_handlers) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_exec_registry_handlers);
		ZVAL_UNDEF(&raidkon_exec_registry_handlers);
	}
}

void raidkon_unified_exec_execute_mshutdown(void)
{
	raidkon_unified_exec_execute_rshutdown();
}
