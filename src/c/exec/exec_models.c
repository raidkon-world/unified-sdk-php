#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "exec_models.h"
#include "exec_helpers.h"
#include "exec_enums.h"
#include "exec_parser.h"

zend_class_entry *raidkon_unified_exec_option_ce;
zend_class_entry *raidkon_unified_exec_spec_ce;
zend_class_entry *raidkon_unified_exec_register_result_ce;
zend_class_entry *raidkon_unified_exec_register_dispatch_ce;
zend_class_entry *raidkon_unified_exec_register_event_ce;
zend_class_entry *raidkon_unified_exec_process_status_ce;
zend_class_entry *raidkon_unified_exec_process_io_descriptor_ce;
zend_class_entry *raidkon_unified_exec_process_pipe_descriptor_ce;
zend_class_entry *raidkon_unified_exec_process_file_descriptor_ce;
zend_class_entry *raidkon_unified_exec_process_redirect_descriptor_ce;

static zend_object *raidkon_exec_option_clone_with(
	zend_object *source,
	zval *mode,
	zval *stdout_print,
	zval *stderr_print,
	zval *capture_stdout,
	zval *capture_stderr,
	zval *control_execute,
	zval *stdin_pipe,
	zval *wait,
	zval *merge_stderr_to_stdout,
	zval *cwd,
	zval *env,
	zval *timeout_seconds,
	zval *priority
)
{
	zval ctor_args[13];
	zval obj_zv;
	zend_function *ctor;
	const char *names[13] = {
		"mode", "stdoutPrint", "stderrPrint", "captureStdout", "captureStderr",
		"controlExecute", "stdinPipe", "wait", "mergeStderrToStdout",
		"cwd", "env", "timeoutSeconds", "priority"
	};
	zval *overrides[13] = {
		mode, stdout_print, stderr_print, capture_stdout, capture_stderr,
		control_execute, stdin_pipe, wait, merge_stderr_to_stdout,
		cwd, env, timeout_seconds, priority
	};

	for (int i = 0; i < 13; i++) {
		if (overrides[i] && Z_TYPE_P(overrides[i]) != IS_UNDEF) {
			ZVAL_COPY(&ctor_args[i], overrides[i]);
			continue;
		}

		{
			zval rv;
			zval *current = zend_read_property(source->ce, source, names[i], strlen(names[i]), 0, &rv);

			if (current) {
				ZVAL_COPY(&ctor_args[i], current);
			} else {
				ZVAL_NULL(&ctor_args[i]);
			}
		}
	}

	object_init_ex(&obj_zv, raidkon_unified_exec_option_ce);
	ctor = raidkon_unified_exec_option_ce->constructor;
	if (ctor) {
		zend_call_known_function(ctor, Z_OBJ(obj_zv), raidkon_unified_exec_option_ce, NULL, 13, ctor_args, NULL);
	}

	for (int i = 0; i < 13; i++) {
		zval_ptr_dtor(&ctor_args[i]);
	}

	return Z_OBJ(obj_zv);
}

/* --- Option --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_option_construct, 0, 0, 13)
	ZEND_ARG_OBJ_INFO(0, mode, ExecuteMode, 0)
	ZEND_ARG_TYPE_INFO(0, stdoutPrint, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, stderrPrint, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, captureStdout, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, captureStderr, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, controlExecute, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, stdinPipe, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, wait, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, mergeStderrToStdout, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, cwd, IS_STRING, 1)
	ZEND_ARG_TYPE_INFO(0, env, IS_ARRAY, 1)
	ZEND_ARG_TYPE_INFO(0, timeoutSeconds, IS_LONG, 1)
	ZEND_ARG_OBJ_INFO(0, priority, SchedulerPriority, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, __construct)
{
	zend_object *mode = NULL;
	zend_bool stdout_print = 0;
	zend_bool stderr_print = 0;
	zend_bool capture_stdout = 1;
	zend_bool capture_stderr = 0;
	zend_bool control_execute = 0;
	zend_bool stdin_pipe = 0;
	zend_bool wait = 1;
	zend_bool merge_stderr_to_stdout = 0;
	zend_string *cwd = NULL;
	zval *env = NULL;
	zend_long timeout_seconds = 0;
	zend_bool timeout_is_null = 1;
	zend_object *priority = NULL;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(0, 13)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(mode, raidkon_unified_exec_mode_ce)
		Z_PARAM_BOOL(stdout_print)
		Z_PARAM_BOOL(stderr_print)
		Z_PARAM_BOOL(capture_stdout)
		Z_PARAM_BOOL(capture_stderr)
		Z_PARAM_BOOL(control_execute)
		Z_PARAM_BOOL(stdin_pipe)
		Z_PARAM_BOOL(wait)
		Z_PARAM_BOOL(merge_stderr_to_stdout)
		Z_PARAM_STR_OR_NULL(cwd)
		Z_PARAM_ARRAY_OR_NULL(env)
		Z_PARAM_LONG_OR_NULL(timeout_seconds, timeout_is_null)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(priority, raidkon_unified_exec_scheduler_priority_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!mode) {
		mode = raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);
	}
	ZVAL_OBJ(&tmp, mode);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "mode", sizeof("mode") - 1, &tmp);

	ZVAL_BOOL(&tmp, stdout_print);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "stdoutPrint", sizeof("stdoutPrint") - 1, &tmp);
	ZVAL_BOOL(&tmp, stderr_print);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "stderrPrint", sizeof("stderrPrint") - 1, &tmp);
	ZVAL_BOOL(&tmp, capture_stdout);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "captureStdout", sizeof("captureStdout") - 1, &tmp);
	ZVAL_BOOL(&tmp, capture_stderr);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "captureStderr", sizeof("captureStderr") - 1, &tmp);
	ZVAL_BOOL(&tmp, control_execute);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "controlExecute", sizeof("controlExecute") - 1, &tmp);
	ZVAL_BOOL(&tmp, stdin_pipe);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "stdinPipe", sizeof("stdinPipe") - 1, &tmp);
	ZVAL_BOOL(&tmp, wait);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "wait", sizeof("wait") - 1, &tmp);
	ZVAL_BOOL(&tmp, merge_stderr_to_stdout);
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "mergeStderrToStdout", sizeof("mergeStderrToStdout") - 1, &tmp);

	if (cwd) {
		ZVAL_STR(&tmp, cwd);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "cwd", sizeof("cwd") - 1, &tmp);

	if (env) {
		ZVAL_COPY(&tmp, env);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "env", sizeof("env") - 1, &tmp);

	if (timeout_is_null) {
		ZVAL_NULL(&tmp);
	} else {
		ZVAL_LONG(&tmp, timeout_seconds);
	}
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "timeoutSeconds", sizeof("timeoutSeconds") - 1, &tmp);

	if (priority) {
		ZVAL_OBJ(&tmp, priority);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_option_ce, Z_OBJ_P(ZEND_THIS), "priority", sizeof("priority") - 1, &tmp);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_defaults, 0, 0, Option, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, defaults)
{
	object_init_ex(return_value, raidkon_unified_exec_option_ce);
	if (raidkon_unified_exec_option_ce->constructor) {
		zend_call_known_function(
			raidkon_unified_exec_option_ce->constructor,
			Z_OBJ_P(return_value),
			raidkon_unified_exec_option_ce,
			NULL,
			0,
			NULL,
			NULL
		);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_mode, 0, 1, Option, 0)
	ZEND_ARG_OBJ_INFO(0, mode, ExecuteMode, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withMode)
{
	zend_object *mode;
	zval override;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS(mode, raidkon_unified_exec_mode_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_OBJ(&override, mode);
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), &override, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_stdout_print, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, stdoutPrint, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withStdoutPrint)
{
	zend_bool stdout_print = 1;
	zval override;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(stdout_print)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&override, stdout_print);
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, &override, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_control_execute, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, controlExecute, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withControlExecute)
{
	zend_bool control_execute = 1;
	zval override;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(control_execute)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&override, control_execute);
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, NULL, &override, NULL, NULL, NULL, NULL, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_cwd, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, cwd, IS_STRING, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withCwd)
{
	zend_string *cwd = NULL;
	zval override;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR_OR_NULL(cwd)
	ZEND_PARSE_PARAMETERS_END();

	if (cwd) {
		ZVAL_STR(&override, cwd);
	} else {
		ZVAL_NULL(&override);
	}
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &override, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_env, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, env, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withEnv)
{
	zval *env = NULL;
	zval override;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY_OR_NULL(env)
	ZEND_PARSE_PARAMETERS_END();

	if (env) {
		ZVAL_COPY(&override, env);
	} else {
		ZVAL_NULL(&override);
	}
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &override, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_capture_stdout, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, captureStdout, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withCaptureStdout)
{
	zend_bool capture_stdout = 1;
	zval override;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(capture_stdout)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&override, capture_stdout);
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, &override, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_capture_stderr, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, captureStderr, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withCaptureStderr)
{
	zend_bool capture_stderr = 1;
	zval override;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(capture_stderr)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&override, capture_stderr);
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, &override, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_wait, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, wait, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withWait)
{
	zend_bool wait = 1;
	zval override;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(wait)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&override, wait);
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, NULL, NULL, NULL, &override, NULL, NULL, NULL, NULL, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_timeout, 0, 1, Option, 0)
	ZEND_ARG_TYPE_INFO(0, timeoutSeconds, IS_LONG, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withTimeout)
{
	zend_long timeout_seconds = 0;
	zend_bool timeout_is_null = 1;
	zval override;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG_OR_NULL(timeout_seconds, timeout_is_null)
	ZEND_PARSE_PARAMETERS_END();

	if (timeout_is_null) {
		ZVAL_NULL(&override);
	} else {
		ZVAL_LONG(&override, timeout_seconds);
	}
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &override, NULL));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_option_with_priority, 0, 1, Option, 0)
	ZEND_ARG_OBJ_INFO(0, priority, SchedulerPriority, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(Option, withPriority)
{
	zend_object *priority = NULL;
	zval override;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(priority, raidkon_unified_exec_scheduler_priority_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (priority) {
		ZVAL_OBJ(&override, priority);
	} else {
		ZVAL_NULL(&override);
	}
	RETURN_OBJ(raidkon_exec_option_clone_with(Z_OBJ_P(ZEND_THIS), NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &override));
}

static const zend_function_entry raidkon_exec_option_methods[] = {
	PHP_ME(Option, __construct, arginfo_raidkon_exec_option_construct, ZEND_ACC_PUBLIC)
	PHP_ME(Option, defaults, arginfo_raidkon_exec_option_defaults, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Option, withMode, arginfo_raidkon_exec_option_with_mode, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withStdoutPrint, arginfo_raidkon_exec_option_with_stdout_print, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withControlExecute, arginfo_raidkon_exec_option_with_control_execute, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withCwd, arginfo_raidkon_exec_option_with_cwd, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withEnv, arginfo_raidkon_exec_option_with_env, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withCaptureStdout, arginfo_raidkon_exec_option_with_capture_stdout, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withCaptureStderr, arginfo_raidkon_exec_option_with_capture_stderr, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withWait, arginfo_raidkon_exec_option_with_wait, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withTimeout, arginfo_raidkon_exec_option_with_timeout, ZEND_ACC_PUBLIC)
	PHP_ME(Option, withPriority, arginfo_raidkon_exec_option_with_priority, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteSpec --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_spec_construct, 0, 0, 6)
	ZEND_ARG_TYPE_INFO(0, raw, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, argv, IS_ARRAY, 1)
	ZEND_ARG_TYPE_INFO(0, shell, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, parsed, ExecutePart, 0)
	ZEND_ARG_TYPE_INFO(0, isPipeline, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, isCompound, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteSpec, __construct)
{
	zend_string *raw, *shell;
	zval *argv = NULL;
	zend_object *parsed;
	zend_bool is_pipeline = 0;
	zend_bool is_compound = 0;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(4, 6)
		Z_PARAM_STR(raw)
		Z_PARAM_ARRAY_OR_NULL(argv)
		Z_PARAM_STR(shell)
		Z_PARAM_OBJ_OF_CLASS(parsed, raidkon_unified_exec_parser_part_ce)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(is_pipeline)
		Z_PARAM_BOOL(is_compound)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&tmp, raw);
	zend_update_property(raidkon_unified_exec_spec_ce, Z_OBJ_P(ZEND_THIS), "raw", sizeof("raw") - 1, &tmp);

	if (argv) {
		ZVAL_COPY(&tmp, argv);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_spec_ce, Z_OBJ_P(ZEND_THIS), "argv", sizeof("argv") - 1, &tmp);

	ZVAL_STR(&tmp, shell);
	zend_update_property(raidkon_unified_exec_spec_ce, Z_OBJ_P(ZEND_THIS), "shell", sizeof("shell") - 1, &tmp);

	ZVAL_OBJ(&tmp, parsed);
	zend_update_property(raidkon_unified_exec_spec_ce, Z_OBJ_P(ZEND_THIS), "parsed", sizeof("parsed") - 1, &tmp);

	ZVAL_BOOL(&tmp, is_pipeline);
	zend_update_property(raidkon_unified_exec_spec_ce, Z_OBJ_P(ZEND_THIS), "isPipeline", sizeof("isPipeline") - 1, &tmp);
	ZVAL_BOOL(&tmp, is_compound);
	zend_update_property(raidkon_unified_exec_spec_ce, Z_OBJ_P(ZEND_THIS), "isCompound", sizeof("isCompound") - 1, &tmp);
}

static const zend_function_entry raidkon_exec_spec_methods[] = {
	PHP_ME(ExecuteSpec, __construct, arginfo_raidkon_exec_spec_construct, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteRegisterResult --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_register_result_construct, 0, 0, 4)
	ZEND_ARG_TYPE_INFO(0, captured, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 1)
	ZEND_ARG_OBJ_INFO(0, option, Option, 1)
	ZEND_ARG_OBJ_INFO(0, response, ExecuteResponseInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterResult, __construct)
{
	zend_bool captured = 0;
	zend_object *spec = NULL;
	zend_object *option = NULL;
	zend_object *response = NULL;
	zval tmp;
	zend_class_entry *response_ce = raidkon_exec_lookup_class("raidkon\\unified\\exec\\interfaces\\ExecuteResponseInterface");

	ZEND_PARSE_PARAMETERS_START(0, 4)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(captured)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(option, raidkon_unified_exec_option_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(response, response_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&tmp, captured);
	zend_update_property(raidkon_unified_exec_register_result_ce, Z_OBJ_P(ZEND_THIS), "captured", sizeof("captured") - 1, &tmp);

	if (spec) {
		ZVAL_OBJ(&tmp, spec);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_register_result_ce, Z_OBJ_P(ZEND_THIS), "spec", sizeof("spec") - 1, &tmp);

	if (option) {
		ZVAL_OBJ(&tmp, option);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_register_result_ce, Z_OBJ_P(ZEND_THIS), "option", sizeof("option") - 1, &tmp);

	if (response) {
		ZVAL_OBJ(&tmp, response);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_register_result_ce, Z_OBJ_P(ZEND_THIS), "response", sizeof("response") - 1, &tmp);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_register_result_pass, 0, 0, ExecuteRegisterResult, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterResult, pass)
{
	object_init_ex(return_value, raidkon_unified_exec_register_result_ce);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_register_result_with, 0, 0, ExecuteRegisterResult, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 1)
	ZEND_ARG_OBJ_INFO(0, option, Option, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterResult, with)
{
	zend_object *spec = NULL;
	zend_object *option = NULL;
	zval args[4];

	ZEND_PARSE_PARAMETERS_START(0, 2)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(option, raidkon_unified_exec_option_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(return_value, raidkon_unified_exec_register_result_ce);
	ZVAL_BOOL(&args[0], 0);
	if (spec) {
		ZVAL_OBJ(&args[1], spec);
	} else {
		ZVAL_NULL(&args[1]);
	}
	if (option) {
		ZVAL_OBJ(&args[2], option);
	} else {
		ZVAL_NULL(&args[2]);
	}
	ZVAL_NULL(&args[3]);
	zend_call_known_function(
		raidkon_unified_exec_register_result_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_unified_exec_register_result_ce,
		NULL,
		4,
		args,
		NULL
	);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_register_result_intercepted, 0, 1, ExecuteRegisterResult, 0)
	ZEND_ARG_OBJ_INFO(0, response, ExecuteResponseInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterResult, intercepted)
{
	zend_object *response;
	zend_class_entry *response_ce = raidkon_exec_lookup_class("raidkon\\unified\\exec\\interfaces\\ExecuteResponseInterface");
	zval args[4];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS(response, response_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(return_value, raidkon_unified_exec_register_result_ce);
	ZVAL_BOOL(&args[0], 1);
	ZVAL_NULL(&args[1]);
	ZVAL_NULL(&args[2]);
	ZVAL_OBJ(&args[3], response);
	zend_call_known_function(
		raidkon_unified_exec_register_result_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_unified_exec_register_result_ce,
		NULL,
		4,
		args,
		NULL
	);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_register_result_is_captured, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterResult, isCaptured)
{
	zval *captured = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "captured");

	RETURN_BOOL(captured && Z_TYPE_P(captured) == IS_TRUE);
}

static const zend_function_entry raidkon_exec_register_result_methods[] = {
	PHP_ME(ExecuteRegisterResult, __construct, arginfo_raidkon_exec_register_result_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteRegisterResult, pass, arginfo_raidkon_exec_register_result_pass, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegisterResult, with, arginfo_raidkon_exec_register_result_with, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegisterResult, intercepted, arginfo_raidkon_exec_register_result_intercepted, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegisterResult, isCaptured, arginfo_raidkon_exec_register_result_is_captured, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteRegisterDispatch --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_register_dispatch_construct, 0, 0, 4)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 0)
	ZEND_ARG_TYPE_INFO(0, captured, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, response, ExecuteResponseInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterDispatch, __construct)
{
	zend_object *spec, *option, *response = NULL;
	zend_bool captured = 0;
	zval tmp;
	zend_class_entry *response_ce = raidkon_exec_lookup_class("raidkon\\unified\\exec\\interfaces\\ExecuteResponseInterface");

	ZEND_PARSE_PARAMETERS_START(2, 4)
		Z_PARAM_OBJ_OF_CLASS(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS(option, raidkon_unified_exec_option_ce)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(captured)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(response, response_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_OBJ(&tmp, spec);
	zend_update_property(raidkon_unified_exec_register_dispatch_ce, Z_OBJ_P(ZEND_THIS), "spec", sizeof("spec") - 1, &tmp);
	ZVAL_OBJ(&tmp, option);
	zend_update_property(raidkon_unified_exec_register_dispatch_ce, Z_OBJ_P(ZEND_THIS), "option", sizeof("option") - 1, &tmp);
	ZVAL_BOOL(&tmp, captured);
	zend_update_property(raidkon_unified_exec_register_dispatch_ce, Z_OBJ_P(ZEND_THIS), "captured", sizeof("captured") - 1, &tmp);

	if (response) {
		ZVAL_OBJ(&tmp, response);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_register_dispatch_ce, Z_OBJ_P(ZEND_THIS), "response", sizeof("response") - 1, &tmp);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_register_dispatch_continuing, 0, 2, ExecuteRegisterDispatch, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterDispatch, continuing)
{
	zend_object *spec, *option;
	zval args[2];

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJ_OF_CLASS(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS(option, raidkon_unified_exec_option_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(return_value, raidkon_unified_exec_register_dispatch_ce);
	ZVAL_OBJ(&args[0], spec);
	ZVAL_OBJ(&args[1], option);
	zend_call_known_function(
		raidkon_unified_exec_register_dispatch_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_unified_exec_register_dispatch_ce,
		NULL,
		2,
		args,
		NULL
	);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_register_dispatch_intercepted, 0, 3, ExecuteRegisterDispatch, 0)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 0)
	ZEND_ARG_OBJ_INFO(0, response, ExecuteResponseInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterDispatch, intercepted)
{
	zend_object *spec, *option, *response;
	zend_class_entry *response_ce = raidkon_exec_lookup_class("raidkon\\unified\\exec\\interfaces\\ExecuteResponseInterface");
	zval args[4];

	ZEND_PARSE_PARAMETERS_START(3, 3)
		Z_PARAM_OBJ_OF_CLASS(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS(option, raidkon_unified_exec_option_ce)
		Z_PARAM_OBJ_OF_CLASS(response, response_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(return_value, raidkon_unified_exec_register_dispatch_ce);
	ZVAL_OBJ(&args[0], spec);
	ZVAL_OBJ(&args[1], option);
	ZVAL_BOOL(&args[2], 1);
	ZVAL_OBJ(&args[3], response);
	zend_call_known_function(
		raidkon_unified_exec_register_dispatch_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_unified_exec_register_dispatch_ce,
		NULL,
		4,
		args,
		NULL
	);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_register_dispatch_is_captured, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterDispatch, isCaptured)
{
	zval *captured = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "captured");

	RETURN_BOOL(captured && Z_TYPE_P(captured) == IS_TRUE);
}

static const zend_function_entry raidkon_exec_register_dispatch_methods[] = {
	PHP_ME(ExecuteRegisterDispatch, __construct, arginfo_raidkon_exec_register_dispatch_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteRegisterDispatch, continuing, arginfo_raidkon_exec_register_dispatch_continuing, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegisterDispatch, intercepted, arginfo_raidkon_exec_register_dispatch_intercepted, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ExecuteRegisterDispatch, isCaptured, arginfo_raidkon_exec_register_dispatch_is_captured, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteRegisterEvent --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_register_event_construct, 0, 0, 2)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteRegisterEvent, __construct)
{
	zend_object *spec, *option;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJ_OF_CLASS(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS(option, raidkon_unified_exec_option_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_OBJ(&tmp, spec);
	zend_update_property(raidkon_unified_exec_register_event_ce, Z_OBJ_P(ZEND_THIS), "spec", sizeof("spec") - 1, &tmp);
	ZVAL_OBJ(&tmp, option);
	zend_update_property(raidkon_unified_exec_register_event_ce, Z_OBJ_P(ZEND_THIS), "option", sizeof("option") - 1, &tmp);
}

static const zend_function_entry raidkon_exec_register_event_methods[] = {
	PHP_ME(ExecuteRegisterEvent, __construct, arginfo_raidkon_exec_register_event_construct, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ProcessStatus --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_process_status_construct, 0, 0, 6)
	ZEND_ARG_OBJ_INFO(0, state, ProcessState, 0)
	ZEND_ARG_TYPE_INFO(0, pid, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, exitCode, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, termSignal, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, stopSignal, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, command, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessStatus, __construct)
{
	zend_object *state;
	zend_long pid, exit_code, term_signal, stop_signal;
	zend_string *command;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(6, 6)
		Z_PARAM_OBJ_OF_CLASS(state, raidkon_unified_exec_process_state_ce)
		Z_PARAM_LONG(pid)
		Z_PARAM_LONG(exit_code)
		Z_PARAM_LONG(term_signal)
		Z_PARAM_LONG(stop_signal)
		Z_PARAM_STR(command)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_OBJ_COPY(&tmp, state);
	zend_update_property(raidkon_unified_exec_process_status_ce, Z_OBJ_P(ZEND_THIS), "state", sizeof("state") - 1, &tmp);
	zval_ptr_dtor(&tmp);
	ZVAL_LONG(&tmp, pid);
	zend_update_property(raidkon_unified_exec_process_status_ce, Z_OBJ_P(ZEND_THIS), "pid", sizeof("pid") - 1, &tmp);
	ZVAL_LONG(&tmp, exit_code);
	zend_update_property(raidkon_unified_exec_process_status_ce, Z_OBJ_P(ZEND_THIS), "exitCode", sizeof("exitCode") - 1, &tmp);
	ZVAL_LONG(&tmp, term_signal);
	zend_update_property(raidkon_unified_exec_process_status_ce, Z_OBJ_P(ZEND_THIS), "termSignal", sizeof("termSignal") - 1, &tmp);
	ZVAL_LONG(&tmp, stop_signal);
	zend_update_property(raidkon_unified_exec_process_status_ce, Z_OBJ_P(ZEND_THIS), "stopSignal", sizeof("stopSignal") - 1, &tmp);
	ZVAL_STR(&tmp, command);
	zend_update_property(raidkon_unified_exec_process_status_ce, Z_OBJ_P(ZEND_THIS), "command", sizeof("command") - 1, &tmp);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_status_is_running, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessStatus, isRunning)
{
	zval *state = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "state");
	zend_object *running = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 1);

	RETURN_BOOL(state && Z_TYPE_P(state) == IS_OBJECT && running && Z_OBJ_P(state) == running);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_process_status_from_proc_array, 0, 1, ProcessStatus, 0)
	ZEND_ARG_TYPE_INFO(0, raw, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessStatus, fromProcArray)
{
	zval *raw;
	zend_object *state;
	zval args[6];

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ARRAY(raw)
	ZEND_PARSE_PARAMETERS_END();

	if (zend_hash_str_find(Z_ARRVAL_P(raw), "running", sizeof("running") - 1) && Z_TYPE_P(zend_hash_str_find(Z_ARRVAL_P(raw), "running", sizeof("running") - 1)) == IS_TRUE) {
		state = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 1);
	} else if (zend_hash_str_find(Z_ARRVAL_P(raw), "stopped", sizeof("stopped") - 1) && Z_TYPE_P(zend_hash_str_find(Z_ARRVAL_P(raw), "stopped", sizeof("stopped") - 1)) == IS_TRUE) {
		state = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 2);
	} else if (zend_hash_str_find(Z_ARRVAL_P(raw), "signaled", sizeof("signaled") - 1) && Z_TYPE_P(zend_hash_str_find(Z_ARRVAL_P(raw), "signaled", sizeof("signaled") - 1)) == IS_TRUE) {
		state = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 3);
	} else {
		state = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 4);
	}

	object_init_ex(return_value, raidkon_unified_exec_process_status_ce);
	ZVAL_OBJ(&args[0], state);
	{
		zval *pid = zend_hash_str_find(Z_ARRVAL_P(raw), "pid", sizeof("pid") - 1);
		zval *exitcode = zend_hash_str_find(Z_ARRVAL_P(raw), "exitcode", sizeof("exitcode") - 1);
		zval *termsig = zend_hash_str_find(Z_ARRVAL_P(raw), "termsig", sizeof("termsig") - 1);
		zval *stopsig = zend_hash_str_find(Z_ARRVAL_P(raw), "stopsig", sizeof("stopsig") - 1);
		zval *command = zend_hash_str_find(Z_ARRVAL_P(raw), "command", sizeof("command") - 1);

		ZVAL_LONG(&args[1], pid && Z_TYPE_P(pid) == IS_LONG ? Z_LVAL_P(pid) : -1);
		ZVAL_LONG(&args[2], exitcode && Z_TYPE_P(exitcode) == IS_LONG ? Z_LVAL_P(exitcode) : -1);
		ZVAL_LONG(&args[3], termsig && Z_TYPE_P(termsig) == IS_LONG ? Z_LVAL_P(termsig) : 0);
		ZVAL_LONG(&args[4], stopsig && Z_TYPE_P(stopsig) == IS_LONG ? Z_LVAL_P(stopsig) : 0);
		if (command && Z_TYPE_P(command) == IS_STRING) {
			ZVAL_STR_COPY(&args[5], Z_STR_P(command));
		} else {
			ZVAL_EMPTY_STRING(&args[5]);
		}
	}
	zend_call_known_function(
		raidkon_unified_exec_process_status_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_unified_exec_process_status_ce,
		NULL,
		6,
		args,
		NULL
	);
	zval_ptr_dtor(&args[5]);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_process_status_unknown, 0, 0, ProcessStatus, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessStatus, unknown)
{
	zend_object *state = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 0);
	zval args[6];

	object_init_ex(return_value, raidkon_unified_exec_process_status_ce);
	ZVAL_OBJ(&args[0], state);
	ZVAL_LONG(&args[1], -1);
	ZVAL_LONG(&args[2], -1);
	ZVAL_LONG(&args[3], 0);
	ZVAL_LONG(&args[4], 0);
	ZVAL_EMPTY_STRING(&args[5]);
	zend_call_known_function(
		raidkon_unified_exec_process_status_ce->constructor,
		Z_OBJ_P(return_value),
		raidkon_unified_exec_process_status_ce,
		NULL,
		6,
		args,
		NULL
	);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_status_to_proc_array, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessStatus, toProcArray)
{
	zval *state, *pid, *exit_code, *term_signal, *stop_signal, *command;
	zend_object *running = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 1);
	zend_object *signaled = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 3);
	zend_object *stopped = raidkon_exec_enum_case_long(raidkon_unified_exec_process_state_ce, 2);

	state = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "state");
	pid = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "pid");
	exit_code = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "exitCode");
	term_signal = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "termSignal");
	stop_signal = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stopSignal");
	command = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "command");

	array_init(return_value);
	if (command && Z_TYPE_P(command) == IS_STRING) {
		add_assoc_str(return_value, "command", zend_string_copy(Z_STR_P(command)));
	} else {
		add_assoc_string(return_value, "command", "");
	}
	add_assoc_long(return_value, "pid", pid && Z_TYPE_P(pid) == IS_LONG ? Z_LVAL_P(pid) : -1);
	add_assoc_bool(return_value, "running", state && Z_TYPE_P(state) == IS_OBJECT && running && Z_OBJ_P(state) == running);
	add_assoc_bool(return_value, "signaled", state && Z_TYPE_P(state) == IS_OBJECT && signaled && Z_OBJ_P(state) == signaled);
	add_assoc_bool(return_value, "stopped", state && Z_TYPE_P(state) == IS_OBJECT && stopped && Z_OBJ_P(state) == stopped);
	add_assoc_long(return_value, "exitcode", exit_code && Z_TYPE_P(exit_code) == IS_LONG ? Z_LVAL_P(exit_code) : -1);
	add_assoc_long(return_value, "termsig", term_signal && Z_TYPE_P(term_signal) == IS_LONG ? Z_LVAL_P(term_signal) : 0);
	add_assoc_long(return_value, "stopsig", stop_signal && Z_TYPE_P(stop_signal) == IS_LONG ? Z_LVAL_P(stop_signal) : 0);
}

static const zend_function_entry raidkon_exec_process_status_methods[] = {
	PHP_ME(ProcessStatus, __construct, arginfo_raidkon_exec_process_status_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessStatus, isRunning, arginfo_raidkon_exec_process_status_is_running, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessStatus, fromProcArray, arginfo_raidkon_exec_process_status_from_proc_array, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ProcessStatus, unknown, arginfo_raidkon_exec_process_status_unknown, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ProcessStatus, toProcArray, arginfo_raidkon_exec_process_status_to_proc_array, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- Process IO descriptors --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_process_pipe_descriptor_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipeDescriptor, __construct)
{
	zend_string *mode;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mode)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&tmp, mode);
	zend_update_property(raidkon_unified_exec_process_pipe_descriptor_ce, Z_OBJ_P(ZEND_THIS), "mode", sizeof("mode") - 1, &tmp);
}

static const zend_function_entry raidkon_exec_process_pipe_descriptor_methods[] = {
	PHP_ME(ProcessPipeDescriptor, __construct, arginfo_raidkon_exec_process_pipe_descriptor_construct, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_process_file_descriptor_construct, 0, 0, 2)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessFileDescriptor, __construct)
{
	zend_string *path, *mode;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_STR(mode)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR(&tmp, path);
	zend_update_property(raidkon_unified_exec_process_file_descriptor_ce, Z_OBJ_P(ZEND_THIS), "path", sizeof("path") - 1, &tmp);
	ZVAL_STR(&tmp, mode);
	zend_update_property(raidkon_unified_exec_process_file_descriptor_ce, Z_OBJ_P(ZEND_THIS), "mode", sizeof("mode") - 1, &tmp);
}

static const zend_function_entry raidkon_exec_process_file_descriptor_methods[] = {
	PHP_ME(ProcessFileDescriptor, __construct, arginfo_raidkon_exec_process_file_descriptor_construct, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_process_redirect_descriptor_construct, 0, 0, 1)
	ZEND_ARG_TYPE_INFO(0, targetFd, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessRedirectDescriptor, __construct)
{
	zend_long target_fd;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(target_fd)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&tmp, target_fd);
	zend_update_property(raidkon_unified_exec_process_redirect_descriptor_ce, Z_OBJ_P(ZEND_THIS), "targetFd", sizeof("targetFd") - 1, &tmp);
}

static const zend_function_entry raidkon_exec_process_redirect_descriptor_methods[] = {
	PHP_ME(ProcessRedirectDescriptor, __construct, arginfo_raidkon_exec_process_redirect_descriptor_construct, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

static void raidkon_exec_models_declare_readonly_props(zend_class_entry *ce, const char **names, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		zend_declare_property_null(ce, names[i], strlen(names[i]), ZEND_ACC_PUBLIC);
	}
}

void raidkon_unified_exec_models_minit(void)
{
	static const char *option_props[] = {
		"mode", "stdoutPrint", "stderrPrint", "captureStdout", "captureStderr",
		"controlExecute", "stdinPipe", "wait", "mergeStderrToStdout",
		"cwd", "env", "timeoutSeconds", "priority"
	};
	static const char *spec_props[] = {"raw", "argv", "shell", "parsed", "isPipeline", "isCompound"};
	static const char *register_result_props[] = {"captured", "spec", "option", "response"};
	static const char *register_dispatch_props[] = {"spec", "option", "captured", "response"};
	static const char *register_event_props[] = {"spec", "option"};
	static const char *process_status_props[] = {"state", "pid", "exitCode", "termSignal", "stopSignal", "command"};

	raidkon_unified_exec_option_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\Option",
		raidkon_exec_option_methods
	);
	raidkon_unified_exec_option_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_models_declare_readonly_props(raidkon_unified_exec_option_ce, option_props, 13);

	raidkon_unified_exec_spec_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteSpec",
		raidkon_exec_spec_methods
	);
	raidkon_unified_exec_spec_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_models_declare_readonly_props(raidkon_unified_exec_spec_ce, spec_props, 6);

	raidkon_unified_exec_register_result_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteRegisterResult",
		raidkon_exec_register_result_methods
	);
	raidkon_unified_exec_register_result_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_models_declare_readonly_props(raidkon_unified_exec_register_result_ce, register_result_props, 4);

	raidkon_unified_exec_register_dispatch_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteRegisterDispatch",
		raidkon_exec_register_dispatch_methods
	);
	raidkon_unified_exec_register_dispatch_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_models_declare_readonly_props(raidkon_unified_exec_register_dispatch_ce, register_dispatch_props, 4);

	raidkon_unified_exec_register_event_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteRegisterEvent",
		raidkon_exec_register_event_methods
	);
	raidkon_unified_exec_register_event_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_models_declare_readonly_props(raidkon_unified_exec_register_event_ce, register_event_props, 2);

	raidkon_unified_exec_process_status_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ProcessStatus",
		raidkon_exec_process_status_methods
	);
	raidkon_unified_exec_process_status_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_models_declare_readonly_props(raidkon_unified_exec_process_status_ce, process_status_props, 6);

	raidkon_unified_exec_process_io_descriptor_ce = NULL;
	{
		zend_class_entry ce;

		INIT_CLASS_ENTRY(ce, "raidkon\\unified\\exec\\ProcessIoDescriptorInterface", NULL);
		raidkon_unified_exec_process_io_descriptor_ce = zend_register_internal_interface(&ce);
	}

	raidkon_unified_exec_process_pipe_descriptor_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ProcessPipeDescriptor",
		raidkon_exec_process_pipe_descriptor_methods
	);
	raidkon_unified_exec_process_pipe_descriptor_ce->ce_flags |= ZEND_ACC_READONLY;
	zend_declare_property_null(raidkon_unified_exec_process_pipe_descriptor_ce, "mode", sizeof("mode") - 1, ZEND_ACC_PUBLIC);
	zend_class_implements(raidkon_unified_exec_process_pipe_descriptor_ce, 1, raidkon_unified_exec_process_io_descriptor_ce);

	raidkon_unified_exec_process_file_descriptor_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ProcessFileDescriptor",
		raidkon_exec_process_file_descriptor_methods
	);
	raidkon_unified_exec_process_file_descriptor_ce->ce_flags |= ZEND_ACC_READONLY;
	zend_declare_property_null(raidkon_unified_exec_process_file_descriptor_ce, "path", sizeof("path") - 1, ZEND_ACC_PUBLIC);
	zend_declare_property_null(raidkon_unified_exec_process_file_descriptor_ce, "mode", sizeof("mode") - 1, ZEND_ACC_PUBLIC);
	zend_class_implements(raidkon_unified_exec_process_file_descriptor_ce, 1, raidkon_unified_exec_process_io_descriptor_ce);

	raidkon_unified_exec_process_redirect_descriptor_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ProcessRedirectDescriptor",
		raidkon_exec_process_redirect_descriptor_methods
	);
	raidkon_unified_exec_process_redirect_descriptor_ce->ce_flags |= ZEND_ACC_READONLY;
	zend_declare_property_null(raidkon_unified_exec_process_redirect_descriptor_ce, "targetFd", sizeof("targetFd") - 1, ZEND_ACC_PUBLIC);
	zend_class_implements(raidkon_unified_exec_process_redirect_descriptor_ce, 1, raidkon_unified_exec_process_io_descriptor_ce);
}

void raidkon_unified_exec_models_mshutdown(void)
{
}
