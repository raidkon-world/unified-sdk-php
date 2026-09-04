#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "exec_process.h"
#include "exec_helpers.h"
#include "exec_models.h"
#include "exec_enums.h"
#include "exec_interfaces.h"
#include "../stream/stream_interfaces.h"
#include "../stream/stream_classes.h"

zend_class_entry *raidkon_unified_exec_process_pipes_ce;
zend_class_entry *raidkon_unified_exec_execute_process_ce;
zend_class_entry *raidkon_unified_exec_execute_response_ce;

static zend_class_entry *raidkon_exec_stream_interface_ce;
static zend_class_entry *raidkon_exec_resource_stream_ce;

static zend_bool raidkon_exec_validate_stream_or_null(zval *zv, const char *fn, const char *param, uint32_t arg_num)
{
	if (!zv || Z_TYPE_P(zv) == IS_UNDEF || Z_TYPE_P(zv) == IS_NULL) {
		return 1;
	}
	if (Z_TYPE_P(zv) != IS_OBJECT
		|| !raidkon_exec_stream_interface_ce
		|| !instanceof_function(Z_OBJCE_P(zv), raidkon_exec_stream_interface_ce)
	) {
		zend_type_error(
			"%s(): Argument #%u ($%s) must be of type %s, %s given",
			fn,
			arg_num,
			param,
			ZSTR_VAL(raidkon_exec_stream_interface_ce->name),
			zend_zval_type_name(zv)
		);
		return 0;
	}

	return 1;
}

static zend_bool raidkon_exec_stream_is_active(zval *stream)
{
	zval ret;
	zend_function *eof_fn;

	if (!stream || Z_TYPE_P(stream) != IS_OBJECT || !raidkon_exec_stream_interface_ce) {
		return 0;
	}

	if (!instanceof_function(Z_OBJCE_P(stream), raidkon_exec_stream_interface_ce)) {
		return 0;
	}

	eof_fn = zend_hash_str_find_ptr(&Z_OBJCE_P(stream)->function_table, "eof", sizeof("eof") - 1);
	if (!eof_fn) {
		return 1;
	}

	zend_call_known_function(eof_fn, Z_OBJ_P(stream), Z_OBJCE_P(stream), &ret, 0, NULL, NULL);
	if (EG(exception)) {
		return 0;
	}

	return Z_TYPE(ret) == IS_FALSE;
}

static void raidkon_exec_stream_release(zval *stream)
{
	zend_function *release_fn;

	if (!stream || Z_TYPE_P(stream) != IS_OBJECT) {
		return;
	}

	if (raidkon_exec_resource_stream_ce && instanceof_function(Z_OBJCE_P(stream), raidkon_exec_resource_stream_ce)) {
		release_fn = zend_hash_str_find_ptr(&Z_OBJCE_P(stream)->function_table, "release", sizeof("release") - 1);
		if (release_fn) {
			zend_call_known_function(release_fn, Z_OBJ_P(stream), Z_OBJCE_P(stream), NULL, 0, NULL, NULL);
		}
		return;
	}

	release_fn = zend_hash_str_find_ptr(&Z_OBJCE_P(stream)->function_table, "release", sizeof("release") - 1);
	if (release_fn) {
		zend_call_known_function(release_fn, Z_OBJ_P(stream), Z_OBJCE_P(stream), NULL, 0, NULL, NULL);
	}
}

/* --- ProcessPipes --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_process_pipes_construct, 0, 0, 3)
	ZEND_ARG_OBJ_INFO(0, stdin, StreamInterface, 1)
	ZEND_ARG_OBJ_INFO(0, stdout, StreamInterface, 1)
	ZEND_ARG_OBJ_INFO(0, stderr, StreamInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipes, __construct)
{
	zval *stdin_zv = NULL, *stdout_zv = NULL, *stderr_zv = NULL;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(0, 3)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(stdin_zv)
		Z_PARAM_ZVAL(stdout_zv)
		Z_PARAM_ZVAL(stderr_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_exec_validate_stream_or_null(stdin_zv, "ProcessPipes::__construct", "stdin", 1)
		|| !raidkon_exec_validate_stream_or_null(stdout_zv, "ProcessPipes::__construct", "stdout", 2)
		|| !raidkon_exec_validate_stream_or_null(stderr_zv, "ProcessPipes::__construct", "stderr", 3)
	) {
		RETURN_THROWS();
	}

	if (stdin_zv && Z_TYPE_P(stdin_zv) != IS_UNDEF && Z_TYPE_P(stdin_zv) != IS_NULL) {
		ZVAL_COPY(&tmp, stdin_zv);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stdin", sizeof("stdin") - 1, &tmp);

	if (stdout_zv && Z_TYPE_P(stdout_zv) != IS_UNDEF && Z_TYPE_P(stdout_zv) != IS_NULL) {
		ZVAL_COPY(&tmp, stdout_zv);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stdout", sizeof("stdout") - 1, &tmp);

	if (stderr_zv && Z_TYPE_P(stderr_zv) != IS_UNDEF && Z_TYPE_P(stderr_zv) != IS_NULL) {
		ZVAL_COPY(&tmp, stderr_zv);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stderr", sizeof("stderr") - 1, &tmp);
}

#define RAIDKON_EXEC_PIPES_GETTER(name, prop) \
ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_process_pipes_get_##name, 0, 0, StreamInterface, 1) \
ZEND_END_ARG_INFO() \
PHP_METHOD(ProcessPipes, get##name) \
{ \
	zval *prop_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), prop); \
	if (!prop_zv || Z_TYPE_P(prop_zv) == IS_NULL) { \
		RETURN_NULL(); \
	} \
	RETURN_COPY(prop_zv); \
}

RAIDKON_EXEC_PIPES_GETTER(Stdin, "stdin")
RAIDKON_EXEC_PIPES_GETTER(Stdout, "stdout")
RAIDKON_EXEC_PIPES_GETTER(Stderr, "stderr")

#define RAIDKON_EXEC_PIPES_HAS(name, prop) \
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_pipes_has_##name, 0, 0, _IS_BOOL, 0) \
ZEND_END_ARG_INFO() \
PHP_METHOD(ProcessPipes, has##name) \
{ \
	zval *prop_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), prop); \
	RETURN_BOOL(raidkon_exec_stream_is_active(prop_zv)); \
}

RAIDKON_EXEC_PIPES_HAS(Stdin, "stdin")
RAIDKON_EXEC_PIPES_HAS(Stdout, "stdout")
RAIDKON_EXEC_PIPES_HAS(Stderr, "stderr")

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_process_pipes_get_primary_stream, 0, 0, StreamInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipes, getPrimaryStream)
{
	zval *stdout_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdout");
	zval *stdin_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdin");

	if (raidkon_exec_stream_is_active(stdout_zv)) {
		RETURN_COPY(stdout_zv);
	}
	if (raidkon_exec_stream_is_active(stdin_zv)) {
		RETURN_COPY(stdin_zv);
	}
	RETURN_NULL();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_pipes_to_proc_array, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipes, toProcArray)
{
	zval *streams[3];
	const char *keys[3] = {"stdin", "stdout", "stderr"};
	zend_ulong idx = 0;

	streams[0] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdin");
	streams[1] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdout");
	streams[2] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stderr");

	array_init(return_value);
	for (int i = 0; i < 3; i++) {
		if (raidkon_exec_stream_is_active(streams[i])) {
			add_index_zval(return_value, (zend_long) i, streams[i]);
		}
	}
	(void) keys;
	(void) idx;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_pipes_to_export_proc_array, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipes, toExportProcArray)
{
	zval *streams[3];

	streams[0] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdin");
	streams[1] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdout");
	streams[2] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stderr");

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] ProcessPipes::toExportProcArray stdin=%d stdout=%d stderr=%d\n",
			streams[0] ? (int) Z_TYPE_P(streams[0]) : -1,
			streams[1] ? (int) Z_TYPE_P(streams[1]) : -1,
			streams[2] ? (int) Z_TYPE_P(streams[2]) : -1);
		fflush(stderr);
	}

	array_init(return_value);
	for (int i = 0; i < 3; i++) {
		if (streams[i] && Z_TYPE_P(streams[i]) == IS_OBJECT) {
			add_index_zval(return_value, (zend_long) i, streams[i]);
		}
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_pipes_release, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipes, release)
{
	zval *streams[3];
	zval null_zv;

	streams[0] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdin");
	streams[1] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stdout");
	streams[2] = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "stderr");

	for (int i = 0; i < 3; i++) {
		raidkon_exec_stream_release(streams[i]);
	}

	ZVAL_NULL(&null_zv);
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stdin", sizeof("stdin") - 1, &null_zv);
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stdout", sizeof("stdout") - 1, &null_zv);
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stderr", sizeof("stderr") - 1, &null_zv);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_process_pipes_set_stdin, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, stream, StreamInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcessPipes, setStdin)
{
	zval *stream;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(stream)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_exec_validate_stream_or_null(stream, "ProcessPipes::setStdin", "stream", 1)) {
		RETURN_THROWS();
	}

	ZVAL_COPY(&tmp, stream);
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stdin", sizeof("stdin") - 1, &tmp);
}

PHP_METHOD(ProcessPipes, setStdout)
{
	zval *stream;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(stream)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_exec_validate_stream_or_null(stream, "ProcessPipes::setStdout", "stream", 1)) {
		RETURN_THROWS();
	}

	ZVAL_COPY(&tmp, stream);
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stdout", sizeof("stdout") - 1, &tmp);
}

PHP_METHOD(ProcessPipes, setStderr)
{
	zval *stream;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(stream)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_exec_validate_stream_or_null(stream, "ProcessPipes::setStderr", "stream", 1)) {
		RETURN_THROWS();
	}

	ZVAL_COPY(&tmp, stream);
	zend_update_property(raidkon_unified_exec_process_pipes_ce, Z_OBJ_P(ZEND_THIS), "stderr", sizeof("stderr") - 1, &tmp);
}

static const zend_function_entry raidkon_exec_process_pipes_methods[] = {
	PHP_ME(ProcessPipes, __construct, arginfo_raidkon_exec_process_pipes_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, setStdin, arginfo_raidkon_exec_process_pipes_set_stdin, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, setStdout, arginfo_raidkon_exec_process_pipes_set_stdin, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, setStderr, arginfo_raidkon_exec_process_pipes_set_stdin, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, getStdin, arginfo_raidkon_exec_process_pipes_get_Stdin, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, getStdout, arginfo_raidkon_exec_process_pipes_get_Stdout, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, getStderr, arginfo_raidkon_exec_process_pipes_get_Stderr, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, hasStdin, arginfo_raidkon_exec_process_pipes_has_Stdin, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, hasStdout, arginfo_raidkon_exec_process_pipes_has_Stdout, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, hasStderr, arginfo_raidkon_exec_process_pipes_has_Stderr, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, getPrimaryStream, arginfo_raidkon_exec_process_pipes_get_primary_stream, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, toProcArray, arginfo_raidkon_exec_process_pipes_to_proc_array, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, toExportProcArray, arginfo_raidkon_exec_process_pipes_to_export_proc_array, ZEND_ACC_PUBLIC)
	PHP_ME(ProcessPipes, release, arginfo_raidkon_exec_process_pipes_release, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteResponse --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_response_construct, 0, 0, 5)
	ZEND_ARG_TYPE_INFO(0, exitCode, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, stdout, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, stderr, IS_STRING, 0)
	ZEND_ARG_OBJ_INFO(0, process, ExecuteProcessInterface, 1)
	ZEND_ARG_OBJ_INFO(0, mode, ExecuteMode, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteResponse, __construct)
{
	zend_long exit_code = 0;
	zend_string *stdout_str = NULL, *stderr_str = NULL;
	zend_object *process = NULL;
	zend_object *mode = NULL;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(0, 5)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(exit_code)
		Z_PARAM_STR(stdout_str)
		Z_PARAM_STR(stderr_str)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(process, raidkon_unified_exec_execute_process_interface_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(mode, raidkon_unified_exec_mode_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!stdout_str) {
		stdout_str = ZSTR_EMPTY_ALLOC();
	}
	if (!stderr_str) {
		stderr_str = ZSTR_EMPTY_ALLOC();
	}
	if (!mode) {
		mode = raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 1);
	}

	ZVAL_LONG(&tmp, exit_code);
	zend_update_property(raidkon_unified_exec_execute_response_ce, Z_OBJ_P(ZEND_THIS), "exitCode", sizeof("exitCode") - 1, &tmp);
	ZVAL_STR(&tmp, stdout_str);
	zend_update_property(raidkon_unified_exec_execute_response_ce, Z_OBJ_P(ZEND_THIS), "stdout", sizeof("stdout") - 1, &tmp);
	ZVAL_STR(&tmp, stderr_str);
	zend_update_property(raidkon_unified_exec_execute_response_ce, Z_OBJ_P(ZEND_THIS), "stderr", sizeof("stderr") - 1, &tmp);
	if (process) {
		ZVAL_OBJ_COPY(&tmp, process);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_execute_response_ce, Z_OBJ_P(ZEND_THIS), "process", sizeof("process") - 1, &tmp);
	ZVAL_OBJ_COPY(&tmp, mode);
	zend_update_property(raidkon_unified_exec_execute_response_ce, Z_OBJ_P(ZEND_THIS), "mode", sizeof("mode") - 1, &tmp);
}

#define RAIDKON_EXEC_RESPONSE_GETTER(name, prop, type) \
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_response_get_##name, 0, 0, type, 0) \
ZEND_END_ARG_INFO() \
PHP_METHOD(ExecuteResponse, get##name) \
{ \
	zval *prop_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), prop); \
	if (!prop_zv) { RETURN_NULL(); } \
	if (type == IS_LONG) { RETURN_LONG(Z_LVAL_P(prop_zv)); } \
	if (type == IS_STRING) { RETURN_STR(Z_STR_P(prop_zv)); } \
	RETURN_COPY(prop_zv); \
}

RAIDKON_EXEC_RESPONSE_GETTER(ExitCode, "exitCode", IS_LONG)
RAIDKON_EXEC_RESPONSE_GETTER(Stdout, "stdout", IS_STRING)
RAIDKON_EXEC_RESPONSE_GETTER(Stderr, "stderr", IS_STRING)

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_response_get_process, 0, 0, ExecuteProcessInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteResponse, getProcess)
{
	zval *prop_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "process");
	if (!prop_zv || Z_TYPE_P(prop_zv) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_COPY(prop_zv);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_response_get_mode, 0, 0, ExecuteMode, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteResponse, getMode)
{
	zval *prop_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "mode");
	if (!prop_zv) {
		RETURN_NULL();
	}
	RETURN_COPY(prop_zv);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_response_is_success, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteResponse, isSuccess)
{
	zval *exit_code = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "exitCode");
	RETURN_BOOL(exit_code && Z_TYPE_P(exit_code) == IS_LONG && Z_LVAL_P(exit_code) == 0);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_response_has_process_control, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteResponse, hasProcessControl)
{
	zval *process = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "process");
	RETURN_BOOL(process && Z_TYPE_P(process) == IS_OBJECT);
}

static const zend_function_entry raidkon_exec_execute_response_methods[] = {
	PHP_ME(ExecuteResponse, __construct, arginfo_raidkon_exec_execute_response_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, getExitCode, arginfo_raidkon_exec_execute_response_get_ExitCode, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, getStdout, arginfo_raidkon_exec_execute_response_get_Stdout, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, getStderr, arginfo_raidkon_exec_execute_response_get_Stderr, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, getProcess, arginfo_raidkon_exec_execute_response_get_process, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, getMode, arginfo_raidkon_exec_execute_response_get_mode, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, isSuccess, arginfo_raidkon_exec_execute_response_is_success, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteResponse, hasProcessControl, arginfo_raidkon_exec_execute_response_has_process_control, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- ExecuteProcess --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_execute_process_construct, 0, 0, 3)
	ZEND_ARG_OBJ_INFO(0, handle, ProcessHandleInterface, 0)
	ZEND_ARG_OBJ_INFO(0, pipes, ProcessPipesInterface, 1)
	ZEND_ARG_OBJ_INFO(0, primaryStream, StreamInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, __construct)
{
	zend_object *handle, *pipes = NULL, *primary_stream = NULL;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 3)
		Z_PARAM_OBJ_OF_CLASS(handle, raidkon_unified_exec_process_handle_interface_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(pipes, raidkon_unified_exec_process_pipes_interface_ce)
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(primary_stream, raidkon_exec_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_OBJ(&tmp, handle);
	zend_update_property(raidkon_unified_exec_execute_process_ce, Z_OBJ_P(ZEND_THIS), "handle", sizeof("handle") - 1, &tmp);
	if (pipes) {
		ZVAL_OBJ(&tmp, pipes);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_execute_process_ce, Z_OBJ_P(ZEND_THIS), "pipes", sizeof("pipes") - 1, &tmp);
	if (primary_stream) {
		ZVAL_OBJ(&tmp, primary_stream);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_execute_process_ce, Z_OBJ_P(ZEND_THIS), "primaryStream", sizeof("primaryStream") - 1, &tmp);
}

static zval *raidkon_exec_process_get_handle(zend_object *obj)
{
	return raidkon_exec_read_property(obj, "handle");
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_process_get_handle, 0, 0, ProcessHandleInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, getHandle)
{
	zval *handle = raidkon_exec_process_get_handle(Z_OBJ_P(ZEND_THIS));
	if (!handle) {
		RETURN_NULL();
	}
	RETURN_COPY(handle);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_process_get_pipes, 0, 0, ProcessPipesInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, getPipes)
{
	zval *pipes = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "pipes");
	if (!pipes || Z_TYPE_P(pipes) == IS_NULL) {
		RETURN_NULL();
	}
	RETURN_COPY(pipes);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_process_get_primary_stream, 0, 0, StreamInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, getPrimaryStream)
{
	zval *primary = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "primaryStream");
	zval *pipes_zv, *pipes_primary, ret;

	if (primary && Z_TYPE_P(primary) == IS_OBJECT && raidkon_exec_stream_is_active(primary)) {
		RETURN_COPY(primary);
	}

	pipes_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "pipes");
	if (!pipes_zv || Z_TYPE_P(pipes_zv) != IS_OBJECT) {
		RETURN_NULL();
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(pipes_zv)->function_table, "getPrimaryStream", sizeof("getPrimaryStream") - 1),
		Z_OBJ_P(pipes_zv),
		Z_OBJCE_P(pipes_zv),
		&ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_process_is_running, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, isRunning)
{
	zval status_ret;

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJ_P(ZEND_THIS)->ce->function_table, "getStatus", sizeof("getStatus") - 1),
		Z_OBJ_P(ZEND_THIS),
		Z_OBJ_P(ZEND_THIS)->ce,
		&status_ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE(status_ret)->function_table, "isRunning", sizeof("isRunning") - 1),
		Z_OBJ(status_ret),
		Z_OBJCE(status_ret),
		return_value,
		0,
		NULL,
		NULL
	);
	zval_ptr_dtor(&status_ret);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_execute_process_get_status, 0, 0, ProcessStatus, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, getStatus)
{
	zval *handle = raidkon_exec_process_get_handle(Z_OBJ_P(ZEND_THIS));
	zval valid_ret, status_ret, args[1], unknown_args[0];
	zend_class_entry *status_ce = raidkon_unified_exec_process_status_ce;

	if (!handle || Z_TYPE_P(handle) != IS_OBJECT) {
		goto unknown;
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(handle)->function_table, "isValid", sizeof("isValid") - 1),
		Z_OBJ_P(handle),
		Z_OBJCE_P(handle),
		&valid_ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception) || Z_TYPE(valid_ret) != IS_TRUE) {
		zval_ptr_dtor(&valid_ret);
		goto unknown;
	}
	zval_ptr_dtor(&valid_ret);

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
		RETURN_THROWS();
	}

	ZVAL_COPY(&args[0], &status_ret);
	raidkon_exec_call_static(status_ce, "fromProcArray", args, 1, return_value);
	zval_ptr_dtor(&status_ret);
	return;

unknown:
	raidkon_exec_call_static(status_ce, "unknown", unknown_args, 0, return_value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_process_kill, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, signal, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, kill)
{
	zend_long signal = 15;
	zval *handle = raidkon_exec_process_get_handle(Z_OBJ_P(ZEND_THIS));
	zval args[1], ret;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(signal)
	ZEND_PARSE_PARAMETERS_END();

	if (!handle || Z_TYPE_P(handle) != IS_OBJECT) {
		RETURN_FALSE;
	}

	ZVAL_LONG(&args[0], signal);
	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(handle)->function_table, "procTerminate", sizeof("procTerminate") - 1),
		Z_OBJ_P(handle),
		Z_OBJCE_P(handle),
		&ret,
		1,
		args,
		NULL
	);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_process_close, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, close)
{
	zval *handle = raidkon_exec_process_get_handle(Z_OBJ_P(ZEND_THIS));
	zval *pipes_zv, ret;

	if (!handle || Z_TYPE_P(handle) != IS_OBJECT) {
		RETURN_LONG(-1);
	}

	pipes_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "pipes");
	if (pipes_zv && Z_TYPE_P(pipes_zv) == IS_OBJECT) {
		zend_call_known_function(
			zend_hash_str_find_ptr(&Z_OBJCE_P(pipes_zv)->function_table, "release", sizeof("release") - 1),
			Z_OBJ_P(pipes_zv),
			Z_OBJCE_P(pipes_zv),
			NULL,
			0,
			NULL,
			NULL
		);
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(handle)->function_table, "procClose", sizeof("procClose") - 1),
		Z_OBJ_P(handle),
		Z_OBJCE_P(handle),
		&ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_LONG(Z_TYPE(ret) == IS_LONG ? Z_LVAL(ret) : -1);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_process_is_closed, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, isClosed)
{
	zval *handle = raidkon_exec_process_get_handle(Z_OBJ_P(ZEND_THIS));
	zval valid_ret;

	if (!handle || Z_TYPE_P(handle) != IS_OBJECT) {
		RETURN_TRUE;
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(handle)->function_table, "isValid", sizeof("isValid") - 1),
		Z_OBJ_P(handle),
		Z_OBJCE_P(handle),
		&valid_ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_BOOL(Z_TYPE(valid_ret) != IS_TRUE);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_process_should_close_handler, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, shouldCloseHandlerWhenResourceCloses)
{
	zval *handle = raidkon_exec_process_get_handle(Z_OBJ_P(ZEND_THIS));
	zval valid_ret;

	if (!handle || Z_TYPE_P(handle) != IS_OBJECT) {
		RETURN_FALSE;
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(handle)->function_table, "isValid", sizeof("isValid") - 1),
		Z_OBJ_P(handle),
		Z_OBJCE_P(handle),
		&valid_ret,
		0,
		NULL,
		NULL
	);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_BOOL(Z_TYPE(valid_ret) == IS_TRUE);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_execute_process_should_release_handler, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ExecuteProcess, shouldReleaseHandlerWhenResourceDestroyed)
{
	RETURN_TRUE;
}

static void raidkon_exec_process_declare_props(zend_class_entry *ce, const char **names, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		zend_declare_property_null(ce, names[i], strlen(names[i]), ZEND_ACC_PUBLIC);
	}
}

static const zend_function_entry raidkon_exec_execute_process_methods[] = {
	PHP_ME(ExecuteProcess, __construct, arginfo_raidkon_exec_execute_process_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, getHandle, arginfo_raidkon_exec_execute_process_get_handle, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, getPipes, arginfo_raidkon_exec_execute_process_get_pipes, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, getPrimaryStream, arginfo_raidkon_exec_execute_process_get_primary_stream, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, isRunning, arginfo_raidkon_exec_execute_process_is_running, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, getStatus, arginfo_raidkon_exec_execute_process_get_status, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, kill, arginfo_raidkon_exec_execute_process_kill, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, close, arginfo_raidkon_exec_execute_process_close, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, isClosed, arginfo_raidkon_exec_execute_process_is_closed, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_exec_execute_process_should_close_handler, ZEND_ACC_PUBLIC)
	PHP_ME(ExecuteProcess, shouldReleaseHandlerWhenResourceDestroyed, arginfo_raidkon_exec_execute_process_should_release_handler, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_exec_process_minit(void)
{
	static const char *process_pipes_props[] = {"stdin", "stdout", "stderr"};
	static const char *execute_response_props[] = {"exitCode", "stdout", "stderr", "process", "mode"};
	static const char *execute_process_props[] = {"handle", "pipes", "primaryStream"};

	raidkon_exec_stream_interface_ce = raidkon_unified_stream_interface_ce;
	raidkon_exec_resource_stream_ce = raidkon_unified_resource_stream_ce;

	raidkon_unified_exec_process_pipes_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ProcessPipes",
		raidkon_exec_process_pipes_methods
	);
	raidkon_unified_exec_process_pipes_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_process_declare_props(raidkon_unified_exec_process_pipes_ce, process_pipes_props, 3);
	if (raidkon_unified_exec_process_pipes_interface_ce) {
		zend_class_implements(raidkon_unified_exec_process_pipes_ce, 1, raidkon_unified_exec_process_pipes_interface_ce);
	}

	raidkon_unified_exec_execute_response_ce = raidkon_exec_register_class(
		"raidkon\\unified\\exec\\ExecuteResponse",
		raidkon_exec_execute_response_methods
	);
	/* Not readonly: EmbedExecuteResponse (codeguard) extends this class. */
	raidkon_exec_process_declare_props(raidkon_unified_exec_execute_response_ce, execute_response_props, 5);
	if (raidkon_unified_exec_execute_response_interface_ce) {
		zend_class_implements(raidkon_unified_exec_execute_response_ce, 1, raidkon_unified_exec_execute_response_interface_ce);
	}

	raidkon_unified_exec_execute_process_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\exec\\ExecuteProcess",
		raidkon_exec_execute_process_methods
	);
	raidkon_unified_exec_execute_process_ce->ce_flags |= ZEND_ACC_READONLY;
	raidkon_exec_process_declare_props(raidkon_unified_exec_execute_process_ce, execute_process_props, 3);
	{
		uint32_t iface_count = 0;
		zend_class_entry *ifaces[2];

		if (raidkon_unified_exec_execute_process_interface_ce) {
			ifaces[iface_count++] = raidkon_unified_exec_execute_process_interface_ce;
		}
		if (raidkon_unified_exec_base_process_interface_ce) {
			ifaces[iface_count++] = raidkon_unified_exec_base_process_interface_ce;
		}
		if (iface_count == 2) {
			zend_class_implements(raidkon_unified_exec_execute_process_ce, 2, ifaces[0], ifaces[1]);
		} else if (iface_count == 1) {
			zend_class_implements(raidkon_unified_exec_execute_process_ce, 1, ifaces[0]);
		}
	}
}

void raidkon_unified_exec_process_mshutdown(void)
{
}
