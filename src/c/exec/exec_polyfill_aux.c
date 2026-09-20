#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_interfaces.h"
#include "ext/standard/php_string.h"
#include "../spl/exceptions.h"
#include "../stream/stream_classes.h"
#include "../stream/stream_interfaces.h"
#include "exec_polyfill_aux.h"
#include "../fs/mount_registry.h"
#include "exec_helpers.h"
#include "exec_models.h"
#include "exec_process.h"
#include "exec_enums.h"
#include "exec_interfaces.h"
#include "exec_internal.h"
#include "process_resource.h"

#include <string.h>

zend_class_entry *raidkon_unified_exec_native_proxy_ce;
zend_class_entry *raidkon_unified_exec_native_proc_handle_ce;
zend_class_entry *raidkon_unified_exec_popen_registry_ce;
zend_class_entry *raidkon_unified_exec_proc_pipe_orphan_registry_ce;

static zend_class_entry *raidkon_exec_native_backed_proc_iface_ce;
static zend_class_entry *raidkon_exec_orphan_release_hook_iface_ce;
static zend_class_entry *raidkon_exec_stream_interface_ce;

static HashTable raidkon_exec_popen_registry;
static HashTable raidkon_exec_orphan_registry;

static zend_long raidkon_exec_pipe_key(zval *pipe)
{
	if (Z_TYPE_P(pipe) == IS_OBJECT) {
		return (zend_long) Z_OBJ_HANDLE_P(pipe);
	}
	if (Z_TYPE_P(pipe) == IS_RESOURCE) {
		return (zend_long) (uintptr_t) Z_RES_HANDLE_P(pipe);
	}

	return -1;
}

static zend_bool raidkon_exec_is_php_stream_handle(zval *handle)
{
	if (Z_TYPE_P(handle) == IS_RESOURCE) {
		return 1;
	}

	if (Z_TYPE_P(handle) == IS_OBJECT) {
		zend_class_entry *resource_ce = raidkon_exec_lookup_class("Resource");

		if (resource_ce && instanceof_function(Z_OBJCE_P(handle), resource_ce)) {
			return 1;
		}
	}

	return 0;
}

static zend_bool raidkon_exec_is_native_proc_resource(zval *native)
{
	return raidkon_exec_is_php_stream_handle(native);
}

static zend_result raidkon_exec_native_invoke(const char *internal, zval *args, uint32_t num_args, zval *return_value)
{
	if (!internal || !return_value) {
		return FAILURE;
	}

	return raidkon_unified_exec_native_call(internal, args, num_args, return_value);
}

static zend_object *raidkon_exec_resource_stream_of(zval *handle)
{
	zval args[1], ret;
	zend_object *stream;

	if (!raidkon_unified_resource_stream_ce || !raidkon_exec_is_php_stream_handle(handle)) {
		return NULL;
	}

	ZVAL_COPY(&args[0], handle);
	if (raidkon_exec_call_static(raidkon_unified_resource_stream_ce, "of", args, 1, &ret) != SUCCESS
		|| Z_TYPE(ret) != IS_OBJECT
	) {
		zval_ptr_dtor(&args[0]);
		return NULL;
	}
	zval_ptr_dtor(&args[0]);

	stream = Z_OBJ(ret);
	GC_ADDREF(stream);
	zval_ptr_dtor(&ret);

	return stream;
}

static zend_bool raidkon_exec_read_bool_prop(zend_object *obj, const char *name)
{
	zval *prop = raidkon_exec_read_property(obj, name);

	return prop && Z_TYPE_P(prop) == IS_TRUE;
}

static void raidkon_exec_build_descriptors(zend_object *option, zval *descriptors)
{
	zval ctor_args[1], pipe_obj, file_args[2], redirect_args[1];

	array_init(descriptors);

	if (raidkon_exec_read_bool_prop(option, "stdinPipe")) {
		object_init_ex(&pipe_obj, raidkon_unified_exec_process_pipe_descriptor_ce);
		ZVAL_STRING(&ctor_args[0], "r");
		if (raidkon_unified_exec_process_pipe_descriptor_ce->constructor) {
			zend_call_known_function(
				raidkon_unified_exec_process_pipe_descriptor_ce->constructor,
				Z_OBJ(pipe_obj),
				raidkon_unified_exec_process_pipe_descriptor_ce,
				NULL,
				1,
				ctor_args,
				NULL
			);
		}
		zval_ptr_dtor(&ctor_args[0]);
		add_index_zval(descriptors, 0, &pipe_obj);
	}

	if (raidkon_exec_read_bool_prop(option, "captureStdout") || raidkon_exec_read_bool_prop(option, "stdoutPrint")) {
		if (raidkon_exec_read_bool_prop(option, "stdoutPrint") && !raidkon_exec_read_bool_prop(option, "captureStdout")) {
			object_init_ex(&pipe_obj, raidkon_unified_exec_process_file_descriptor_ce);
			ZVAL_STRING(&file_args[0], "php://stdout");
			ZVAL_STRING(&file_args[1], "w");
			if (raidkon_unified_exec_process_file_descriptor_ce->constructor) {
				zend_call_known_function(
					raidkon_unified_exec_process_file_descriptor_ce->constructor,
					Z_OBJ(pipe_obj),
					raidkon_unified_exec_process_file_descriptor_ce,
					NULL,
					2,
					file_args,
					NULL
				);
			}
			zval_ptr_dtor(&file_args[0]);
			zval_ptr_dtor(&file_args[1]);
		} else {
			object_init_ex(&pipe_obj, raidkon_unified_exec_process_pipe_descriptor_ce);
			ZVAL_STRING(&ctor_args[0], "w");
			if (raidkon_unified_exec_process_pipe_descriptor_ce->constructor) {
				zend_call_known_function(
					raidkon_unified_exec_process_pipe_descriptor_ce->constructor,
					Z_OBJ(pipe_obj),
					raidkon_unified_exec_process_pipe_descriptor_ce,
					NULL,
					1,
					ctor_args,
					NULL
				);
			}
			zval_ptr_dtor(&ctor_args[0]);
		}
		add_index_zval(descriptors, 1, &pipe_obj);
	}

	if (raidkon_exec_read_bool_prop(option, "mergeStderrToStdout") && zend_hash_index_exists(Z_ARRVAL_P(descriptors), 1)) {
		object_init_ex(&pipe_obj, raidkon_unified_exec_process_redirect_descriptor_ce);
		ZVAL_LONG(&redirect_args[0], 1);
		if (raidkon_unified_exec_process_redirect_descriptor_ce->constructor) {
			zend_call_known_function(
				raidkon_unified_exec_process_redirect_descriptor_ce->constructor,
				Z_OBJ(pipe_obj),
				raidkon_unified_exec_process_redirect_descriptor_ce,
				NULL,
				1,
				redirect_args,
				NULL
			);
		}
		add_index_zval(descriptors, 2, &pipe_obj);
	} else if (raidkon_exec_read_bool_prop(option, "captureStderr") || raidkon_exec_read_bool_prop(option, "stderrPrint")) {
		if (raidkon_exec_read_bool_prop(option, "stderrPrint") && !raidkon_exec_read_bool_prop(option, "captureStderr")) {
			object_init_ex(&pipe_obj, raidkon_unified_exec_process_file_descriptor_ce);
			ZVAL_STRING(&file_args[0], "php://stderr");
			ZVAL_STRING(&file_args[1], "w");
			if (raidkon_unified_exec_process_file_descriptor_ce->constructor) {
				zend_call_known_function(
					raidkon_unified_exec_process_file_descriptor_ce->constructor,
					Z_OBJ(pipe_obj),
					raidkon_unified_exec_process_file_descriptor_ce,
					NULL,
					2,
					file_args,
					NULL
				);
			}
			zval_ptr_dtor(&file_args[0]);
			zval_ptr_dtor(&file_args[1]);
		} else {
			object_init_ex(&pipe_obj, raidkon_unified_exec_process_pipe_descriptor_ce);
			ZVAL_STRING(&ctor_args[0], "w");
			if (raidkon_unified_exec_process_pipe_descriptor_ce->constructor) {
				zend_call_known_function(
					raidkon_unified_exec_process_pipe_descriptor_ce->constructor,
					Z_OBJ(pipe_obj),
					raidkon_unified_exec_process_pipe_descriptor_ce,
					NULL,
					1,
					ctor_args,
					NULL
				);
			}
			zval_ptr_dtor(&ctor_args[0]);
		}
		add_index_zval(descriptors, 2, &pipe_obj);
	}
}

static void raidkon_exec_append_native_descriptor(zend_object *descriptor, zval *entry)
{
	zval mode_zv, path_zv, target_zv, kind;

	if (instanceof_function(descriptor->ce, raidkon_unified_exec_process_pipe_descriptor_ce)) {
		mode_zv = *raidkon_exec_read_property(descriptor, "mode");
		array_init(entry);
		ZVAL_STRING(&kind, "pipe");
		add_index_zval(entry, 0, &kind);
		add_next_index_zval(entry, &mode_zv);
		return;
	}

	if (instanceof_function(descriptor->ce, raidkon_unified_exec_process_file_descriptor_ce)) {
		path_zv = *raidkon_exec_read_property(descriptor, "path");
		mode_zv = *raidkon_exec_read_property(descriptor, "mode");
		array_init(entry);
		ZVAL_STRING(&kind, "file");
		add_index_zval(entry, 0, &kind);
		add_next_index_zval(entry, &path_zv);
		add_next_index_zval(entry, &mode_zv);
		return;
	}

	if (instanceof_function(descriptor->ce, raidkon_unified_exec_process_redirect_descriptor_ce)) {
		target_zv = *raidkon_exec_read_property(descriptor, "targetFd");
		array_init(entry);
		ZVAL_STRING(&kind, "redirect");
		add_index_zval(entry, 0, &kind);
		add_next_index_zval(entry, &target_zv);
		return;
	}

	zend_throw_exception(zend_ce_exception, "unsupported process IO descriptor", 0);
}

static void raidkon_exec_to_native_descriptors(zval *descriptors, zval *native)
{
	zval *descriptor;
	zend_ulong idx;

	array_init(native);
	ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(descriptors), idx, descriptor) {
		zval entry;
		raidkon_exec_append_native_descriptor(Z_OBJ_P(descriptor), &entry);
		if (EG(exception)) {
			return;
		}
		add_index_zval(native, (zend_long) idx, &entry);
	} ZEND_HASH_FOREACH_END();
}

static zend_object *raidkon_exec_pipes_from_native_array(zval *pipes)
{
	zval ctor_args[3], pipes_obj, *item;
	zend_ulong idx;
	zend_object *stdin_obj = NULL, *stdout_obj = NULL, *stderr_obj = NULL;

	ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL_P(pipes), idx, item) {
		zend_object *stream = raidkon_exec_resource_stream_of(item);

		switch (idx) {
			case 0: stdin_obj = stream; break;
			case 1: stdout_obj = stream; break;
			case 2: stderr_obj = stream; break;
		}
	} ZEND_HASH_FOREACH_END();

	object_init_ex(&pipes_obj, raidkon_unified_exec_process_pipes_ce);
	if (stdin_obj) {
		ZVAL_OBJ_COPY(&ctor_args[0], stdin_obj);
	} else {
		ZVAL_NULL(&ctor_args[0]);
	}
	if (stdout_obj) {
		ZVAL_OBJ_COPY(&ctor_args[1], stdout_obj);
	} else {
		ZVAL_NULL(&ctor_args[1]);
	}
	if (stderr_obj) {
		ZVAL_OBJ_COPY(&ctor_args[2], stderr_obj);
	} else {
		ZVAL_NULL(&ctor_args[2]);
	}
	if (raidkon_unified_exec_process_pipes_ce->constructor) {
		zend_call_known_function(
			raidkon_unified_exec_process_pipes_ce->constructor,
			Z_OBJ(pipes_obj),
			raidkon_unified_exec_process_pipes_ce,
			NULL,
			3,
			ctor_args,
			NULL
		);
	}
	zval_ptr_dtor(&ctor_args[0]);
	zval_ptr_dtor(&ctor_args[1]);
	zval_ptr_dtor(&ctor_args[2]);

	if (stdin_obj) {
		OBJ_RELEASE(stdin_obj);
	}
	if (stdout_obj) {
		OBJ_RELEASE(stdout_obj);
	}
	if (stderr_obj) {
		OBJ_RELEASE(stderr_obj);
	}

	{
		zend_object *result = Z_OBJ(pipes_obj);

		GC_ADDREF(result);
		return result;
	}
}

/* --- NativeProcHandle --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_native_proc_handle_construct, 0, 0, 1)
	ZEND_ARG_INFO(0, native)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProcHandle, __construct)
{
	zval *native, tmp;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(native)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&tmp, native);
	zend_update_property(raidkon_unified_exec_native_proc_handle_ce, Z_OBJ_P(ZEND_THIS), "native", sizeof("native") - 1, &tmp);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proc_handle_is_valid, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProcHandle, isValid)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");

	RETURN_BOOL(native && raidkon_exec_is_native_proc_resource(native));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proc_handle_get_registry_key, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProcHandle, getRegistryKey)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_LONG(-1);
	}
	if (Z_TYPE_P(native) == IS_OBJECT) {
		RETURN_LONG((zend_long) Z_OBJ_HANDLE_P(native));
	}
	RETURN_LONG((zend_long) (uintptr_t) Z_RES_HANDLE_P(native));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proc_handle_proc_close, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProcHandle, procClose)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval args[1], ret;

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_LONG(-1);
	}

	ZVAL_COPY(&args[0], native);
	if (raidkon_exec_native_invoke("proc_close", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_LONG(-1);
	}
	zval_ptr_dtor(&args[0]);
	RETURN_LONG(Z_TYPE(ret) == IS_LONG ? Z_LVAL(ret) : -1);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proc_handle_proc_get_status, 0, 0, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProcHandle, procGetStatus)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval args[1], ret;

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_EMPTY_ARRAY();
	}

	ZVAL_COPY(&args[0], native);
	if (raidkon_exec_native_invoke("proc_get_status", args, 1, &ret) != SUCCESS || Z_TYPE(ret) != IS_ARRAY) {
		zval_ptr_dtor(&args[0]);
		RETURN_EMPTY_ARRAY();
	}
	zval_ptr_dtor(&args[0]);
	RETURN_COPY_VALUE(&ret);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proc_handle_proc_terminate, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, signal, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProcHandle, procTerminate)
{
	zend_long signal = 15;
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(signal)
	ZEND_PARSE_PARAMETERS_END();

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], native);
	ZVAL_LONG(&args[1], signal);
	if (raidkon_exec_native_invoke("proc_terminate", args, 2, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		RETURN_FALSE;
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

static const zend_function_entry raidkon_exec_native_proc_handle_methods[] = {
	PHP_ME(NativeProcHandle, __construct, arginfo_raidkon_exec_native_proc_handle_construct, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProcHandle, isValid, arginfo_raidkon_exec_native_proc_handle_is_valid, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProcHandle, getRegistryKey, arginfo_raidkon_exec_native_proc_handle_get_registry_key, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProcHandle, procClose, arginfo_raidkon_exec_native_proc_handle_proc_close, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProcHandle, procGetStatus, arginfo_raidkon_exec_native_proc_handle_proc_get_status, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProcHandle, procTerminate, arginfo_raidkon_exec_native_proc_handle_proc_terminate, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- NativeProxy --- */

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_exec_native_proxy_construct, 0, 0, 2)
	ZEND_ARG_INFO(0, native)
	ZEND_ARG_OBJ_INFO(0, pipes, ProcessPipesInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProxy, __construct)
{
	zval *native;
	zend_object *pipes_obj = NULL;
	zval tmp;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_ZVAL(native)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJ_OF_CLASS_OR_NULL(pipes_obj, raidkon_unified_exec_process_pipes_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&tmp, native);
	zend_update_property(raidkon_unified_exec_native_proxy_ce, Z_OBJ_P(ZEND_THIS), "native", sizeof("native") - 1, &tmp);
	if (pipes_obj) {
		ZVAL_OBJ_COPY(&tmp, pipes_obj);
	} else {
		ZVAL_NULL(&tmp);
	}
	zend_update_property(raidkon_unified_exec_native_proxy_ce, Z_OBJ_P(ZEND_THIS), "pipes", sizeof("pipes") - 1, &tmp);
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_native_proxy_run, 0, 2, ExecuteProcessInterface, 1)
	ZEND_ARG_OBJ_INFO(0, spec, ExecuteSpec, 0)
	ZEND_ARG_OBJ_INFO(0, option, Option, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProxy, run)
{
	zend_object *spec, *option;
	zval *argv, *shell, *is_pipeline, *mode;
	zend_object *direct_mode;
	zend_bool use_direct_argv = 0;
	zval command, descriptors, native_desc, pipes, native_args[6], native_ret, proxy_args[2], proxy_obj;
	zend_object *pipes_obj = NULL;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJ_OF_CLASS(spec, raidkon_unified_exec_spec_ce)
		Z_PARAM_OBJ_OF_CLASS(option, raidkon_unified_exec_option_ce)
	ZEND_PARSE_PARAMETERS_END();

	mode = raidkon_exec_read_property(option, "mode");
	direct_mode = raidkon_exec_enum_case_long(raidkon_unified_exec_mode_ce, 2);
	argv = raidkon_exec_read_property(spec, "argv");
	is_pipeline = raidkon_exec_read_property(spec, "isPipeline");
	if (mode && Z_TYPE_P(mode) == IS_OBJECT && direct_mode
		&& Z_OBJ_P(mode) == direct_mode
		&& argv && Z_TYPE_P(argv) == IS_ARRAY
		&& (!is_pipeline || Z_TYPE_P(is_pipeline) != IS_TRUE)
	) {
		use_direct_argv = 1;
	}

	if (use_direct_argv) {
		ZVAL_COPY(&command, argv);
	} else {
		shell = raidkon_exec_read_property(spec, "shell");
		if (!shell) {
			RETURN_NULL();
		}
		ZVAL_COPY(&command, shell);
	}

	raidkon_exec_build_descriptors(option, &descriptors);

	raidkon_exec_to_native_descriptors(&descriptors, &native_desc);
	if (EG(exception)) {
		zval_ptr_dtor(&command);
		zval_ptr_dtor(&descriptors);
		RETURN_THROWS();
	}

	array_init(&pipes);
	ZVAL_MAKE_REF(&pipes);
	ZVAL_COPY(&native_args[0], &command);
	ZVAL_COPY(&native_args[1], &native_desc);
	ZVAL_COPY(&native_args[2], &pipes);
	{
		zval *cwd = raidkon_exec_read_property(option, "cwd");
		zval *env = raidkon_exec_read_property(option, "env");

		if (cwd && Z_TYPE_P(cwd) != IS_NULL && !raidkon_exec_proc_open_cwd_is_virtual_mount(cwd)) {
			ZVAL_COPY(&native_args[3], cwd);
		} else {
			ZVAL_NULL(&native_args[3]);
		}
		if (env && Z_TYPE_P(env) != IS_NULL) {
			ZVAL_COPY(&native_args[4], env);
		} else {
			ZVAL_NULL(&native_args[4]);
		}
	}
	if (use_direct_argv) {
		zval opts;
		array_init(&opts);
		add_assoc_bool(&opts, "bypass_shell", 1);
		ZVAL_COPY_VALUE(&native_args[5], &opts);
	} else {
		zval opts;
		array_init(&opts);
		ZVAL_COPY_VALUE(&native_args[5], &opts);
	}

	if (raidkon_unified_exec_native_call("proc_open", native_args, 6, &native_ret) != SUCCESS
		|| !raidkon_exec_is_native_proc_resource(&native_ret)
	) {
		zval_ptr_dtor(&command);
		zval_ptr_dtor(&descriptors);
		zval_ptr_dtor(&native_desc);
		zval_ptr_dtor(&native_args[0]);
		zval_ptr_dtor(&native_args[1]);
		zval_ptr_dtor(&native_args[2]);
		zval_ptr_dtor(&native_args[3]);
		zval_ptr_dtor(&native_args[4]);
		zval_ptr_dtor(&native_args[5]);
		zval_ptr_dtor(&native_ret);
		RETURN_NULL();
	}

	{
		zval *pipes_arr = Z_TYPE(pipes) == IS_REFERENCE ? Z_REFVAL_P(&pipes) : &pipes;

		if (pipes_arr && Z_TYPE_P(pipes_arr) == IS_ARRAY) {
			pipes_obj = raidkon_exec_pipes_from_native_array(pipes_arr);
		}
	}

	object_init_ex(&proxy_obj, raidkon_unified_exec_native_proxy_ce);
	ZVAL_COPY(&proxy_args[0], &native_ret);
	if (pipes_obj) {
		ZVAL_OBJ_COPY(&proxy_args[1], pipes_obj);
	} else {
		ZVAL_NULL(&proxy_args[1]);
	}
	if (raidkon_unified_exec_native_proxy_ce->constructor) {
		zend_call_known_function(
			raidkon_unified_exec_native_proxy_ce->constructor,
			Z_OBJ(proxy_obj),
			raidkon_unified_exec_native_proxy_ce,
			NULL,
			2,
			proxy_args,
			NULL
		);
	}
	if (EG(exception)) {
		if (pipes_obj) {
			OBJ_RELEASE(pipes_obj);
		}
		RETURN_THROWS();
	}
	if (pipes_obj) {
		OBJ_RELEASE(pipes_obj);
	}

	/* pipes and native_args[2] share the same reference; drop the duplicate slot before unwind. */
	ZVAL_UNDEF(&pipes);

	RETURN_OBJ_COPY(Z_OBJ(proxy_obj));
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_native_proxy_get_handle, 0, 0, ProcessHandleInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProxy, getHandle)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval ctor_args[1], handle_obj;

	if (!native) {
		zend_throw_exception(zend_ce_exception, "NativeProxy handle missing", 0);
		RETURN_THROWS();
	}

	object_init_ex(&handle_obj, raidkon_unified_exec_native_proc_handle_ce);
	ZVAL_COPY(&ctor_args[0], native);
	if (raidkon_unified_exec_native_proc_handle_ce->constructor) {
		zend_call_known_function(
			raidkon_unified_exec_native_proc_handle_ce->constructor,
			Z_OBJ(handle_obj),
			raidkon_unified_exec_native_proc_handle_ce,
			NULL,
			1,
			ctor_args,
			NULL
		);
	}
	zval_ptr_dtor(&ctor_args[0]);
	RETURN_OBJ(Z_OBJ(handle_obj));
}

#define RAIDKON_EXEC_NATIVE_PROXY_COPY_PROP(method, prop) \
PHP_METHOD(NativeProxy, method) \
{ \
	zval *prop_zv = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), prop); \
	if (!prop_zv || Z_TYPE_P(prop_zv) == IS_NULL) { \
		RETURN_NULL(); \
	} \
	RETURN_COPY(prop_zv); \
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_native_proxy_get_pipes, 0, 0, ProcessPipesInterface, 1)
ZEND_END_ARG_INFO()
RAIDKON_EXEC_NATIVE_PROXY_COPY_PROP(getPipes, "pipes")

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_native_proxy_get_primary_stream, 0, 0, StreamInterface, 1)
ZEND_END_ARG_INFO()

PHP_METHOD(NativeProxy, getPrimaryStream)
{
	zval *pipes = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "pipes");
	zval ret;

	if (!pipes || Z_TYPE_P(pipes) != IS_OBJECT) {
		RETURN_NULL();
	}
	zend_call_known_function(
		zend_hash_str_find_ptr(&Z_OBJCE_P(pipes)->function_table, "getPrimaryStream", sizeof("getPrimaryStream") - 1),
		Z_OBJ_P(pipes),
		Z_OBJCE_P(pipes),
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

PHP_METHOD(NativeProxy, isRunning)
{
	zval status_ret, running_ret;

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
		&running_ret,
		0,
		NULL,
		NULL
	);
	zval_ptr_dtor(&status_ret);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&running_ret);
}

PHP_METHOD(NativeProxy, getStatus)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval status_args[1], unknown_args[0];

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		raidkon_exec_call_static(raidkon_unified_exec_process_status_ce, "unknown", unknown_args, 0, return_value);
		return;
	}

	{
		zval args[1], status_arr;
		ZVAL_COPY(&args[0], native);
		if (raidkon_exec_native_invoke("proc_get_status", args, 1, &status_arr) != SUCCESS || Z_TYPE(status_arr) != IS_ARRAY) {
			zval_ptr_dtor(&args[0]);
			raidkon_exec_call_static(raidkon_unified_exec_process_status_ce, "unknown", unknown_args, 0, return_value);
			return;
		}
		zval_ptr_dtor(&args[0]);
		ZVAL_COPY(&status_args[0], &status_arr);
		raidkon_exec_call_static(raidkon_unified_exec_process_status_ce, "fromProcArray", status_args, 1, return_value);
		zval_ptr_dtor(&status_arr);
	}
}

PHP_METHOD(NativeProxy, kill)
{
	zend_long signal = 15;
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(signal)
	ZEND_PARSE_PARAMETERS_END();

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], native);
	ZVAL_LONG(&args[1], signal);
	if (raidkon_exec_native_invoke("proc_terminate", args, 2, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		RETURN_FALSE;
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

PHP_METHOD(NativeProxy, close)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");
	zval *pipes = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "pipes");
	zval args[1], ret;

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_LONG(-1);
	}

	if (pipes && Z_TYPE_P(pipes) == IS_OBJECT) {
		zend_call_known_function(
			zend_hash_str_find_ptr(&Z_OBJCE_P(pipes)->function_table, "release", sizeof("release") - 1),
			Z_OBJ_P(pipes),
			Z_OBJCE_P(pipes),
			NULL,
			0,
			NULL,
			NULL
		);
	}

	ZVAL_COPY(&args[0], native);
	if (raidkon_exec_native_invoke("proc_close", args, 1, &ret) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_LONG(-1);
	}
	zval_ptr_dtor(&args[0]);
	RETURN_LONG(Z_TYPE(ret) == IS_LONG ? Z_LVAL(ret) : -1);
}

PHP_METHOD(NativeProxy, getNativeResource)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");

	if (!native || !raidkon_exec_is_native_proc_resource(native)) {
		RETURN_NULL();
	}
	RETURN_COPY(native);
}

PHP_METHOD(NativeProxy, isClosed)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");

	RETURN_BOOL(!native || !raidkon_exec_is_native_proc_resource(native));
}

PHP_METHOD(NativeProxy, shouldCloseHandlerWhenResourceCloses)
{
	zval *native = raidkon_exec_read_property(Z_OBJ_P(ZEND_THIS), "native");

	RETURN_BOOL(native && raidkon_exec_is_native_proc_resource(native));
}

PHP_METHOD(NativeProxy, shouldReleaseHandlerWhenResourceDestroyed)
{
	RETURN_TRUE;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_is_running, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_exec_native_proxy_get_status, 0, 0, ProcessStatus, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_kill, 0, 0, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, signal, IS_LONG, 0, "15")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_close, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_get_native_resource, 0, 0, IS_MIXED, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_is_closed, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_should_close_handler, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_native_proxy_should_release_handler, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

static const zend_function_entry raidkon_exec_native_proxy_methods[] = {
	PHP_ME(NativeProxy, __construct, arginfo_raidkon_exec_native_proxy_construct, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, run, arginfo_raidkon_exec_native_proxy_run, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(NativeProxy, getHandle, arginfo_raidkon_exec_native_proxy_get_handle, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, getPipes, arginfo_raidkon_exec_native_proxy_get_pipes, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, getPrimaryStream, arginfo_raidkon_exec_native_proxy_get_primary_stream, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, isRunning, arginfo_raidkon_exec_native_proxy_is_running, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, getStatus, arginfo_raidkon_exec_native_proxy_get_status, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, kill, arginfo_raidkon_exec_native_proxy_kill, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, close, arginfo_raidkon_exec_native_proxy_close, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, getNativeResource, arginfo_raidkon_exec_native_proxy_get_native_resource, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, isClosed, arginfo_raidkon_exec_native_proxy_is_closed, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_exec_native_proxy_should_close_handler, ZEND_ACC_PUBLIC)
	PHP_ME(NativeProxy, shouldReleaseHandlerWhenResourceDestroyed, arginfo_raidkon_exec_native_proxy_should_release_handler, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

/* --- PopenRegistry --- */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_popen_registry_register, 0, 2, IS_VOID, 0)
	ZEND_ARG_INFO(0, pipe)
	ZEND_ARG_OBJ_INFO(0, process, ExecuteProcessInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(PopenRegistry, register)
{
	zval *pipe, *process_zv;
	zend_object *process;
	zend_long key;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_ZVAL(pipe)
		Z_PARAM_OBJECT_OF_CLASS(process_zv, raidkon_unified_exec_execute_process_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(pipe) != IS_RESOURCE) {
		return;
	}

	process = Z_OBJ_P(process_zv);
	key = raidkon_exec_pipe_key(pipe);
	if (key < 0) {
		return;
	}

	GC_ADDREF(process);
	{
		zval stored;
		ZVAL_OBJ(&stored, process);
		zend_hash_index_update(&raidkon_exec_popen_registry, (zend_ulong) key, &stored);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_popen_registry_has, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_INFO(0, pipe)
ZEND_END_ARG_INFO()

PHP_METHOD(PopenRegistry, has)
{
	zval *pipe;
	zend_long key;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(pipe)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(pipe) != IS_RESOURCE) {
		RETURN_FALSE;
	}
	key = raidkon_exec_pipe_key(pipe);
	RETURN_BOOL(key >= 0 && zend_hash_index_exists(&raidkon_exec_popen_registry, (zend_ulong) key));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_popen_registry_close, 0, 1, IS_LONG, 0)
	ZEND_ARG_INFO(0, pipe)
ZEND_END_ARG_INFO()

PHP_METHOD(PopenRegistry, close)
{
	zval *pipe;
	zend_long key;
	zend_object *process = NULL;
	zval args[1], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(pipe)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_TYPE_P(pipe) != IS_RESOURCE) {
		RETURN_LONG(-1);
	}

	key = raidkon_exec_pipe_key(pipe);
	if (key < 0) {
		RETURN_LONG(-1);
	}

	process = zend_hash_index_find_ptr(&raidkon_exec_popen_registry, (zend_ulong) key);
	zend_hash_index_del(&raidkon_exec_popen_registry, (zend_ulong) key);

	if (!process) {
		ZVAL_COPY(&args[0], pipe);
		if (raidkon_exec_native_invoke("pclose", args, 1, &ret) != SUCCESS) {
			zval_ptr_dtor(&args[0]);
			RETURN_LONG(-1);
		}
		zval_ptr_dtor(&args[0]);
		RETURN_LONG(Z_TYPE(ret) == IS_LONG ? Z_LVAL(ret) : -1);
	}

	{
		zval fclose_fn, fclose_args[1], fclose_ret;
		ZVAL_STRING(&fclose_fn, "fclose");
		ZVAL_COPY(&fclose_args[0], pipe);
		call_user_function(EG(function_table), NULL, &fclose_fn, &fclose_ret, 1, fclose_args);
		zval_ptr_dtor(&fclose_fn);
		zval_ptr_dtor(&fclose_args[0]);
		zval_ptr_dtor(&fclose_ret);
	}

	zend_call_known_function(
		zend_hash_str_find_ptr(&process->ce->function_table, "close", sizeof("close") - 1),
		process,
		process->ce,
		&ret,
		0,
		NULL,
		NULL
	);
	OBJ_RELEASE(process);
	raidkon_exec_drain_deferred_php_shutdowns();
	RETURN_LONG(Z_TYPE(ret) == IS_LONG ? Z_LVAL(ret) : -1);
}

static const zend_function_entry raidkon_exec_popen_registry_methods[] = {
	PHP_ME(PopenRegistry, register, arginfo_raidkon_exec_popen_registry_register, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(PopenRegistry, has, arginfo_raidkon_exec_popen_registry_has, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(PopenRegistry, close, arginfo_raidkon_exec_popen_registry_close, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

/* --- ProcPipeOrphanRegistry --- */

bool raidkon_exec_orphan_registry_is_empty(void)
{
	return zend_hash_num_elements(&raidkon_exec_orphan_registry) == 0;
}

void raidkon_unified_exec_notify_pipe_closed(zend_object *stream)
{
	static zend_class_entry *registry_ce = NULL;
	zval args[1], ret;

	if (!stream) {
		return;
	}

	if (!registry_ce) {
		registry_ce = raidkon_exec_lookup_class("raidkon\\unified\\polyfill\\exec\\ProcPipeOrphanRegistry");
	}
	if (!registry_ce) {
		return;
	}

	ZVAL_OBJ_COPY(&args[0], stream);
	raidkon_exec_call_static(registry_ce, "notifyPipeClosed", args, 1, &ret);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&ret);
}

void raidkon_unified_exec_orphan_hooks_only(zend_object *process)
{
	zend_function *orphan_hook_fn;

	if (!process) {
		return;
	}

	if (raidkon_exec_orphan_release_hook_iface_ce
		&& instanceof_function(process->ce, raidkon_exec_orphan_release_hook_iface_ce)
	) {
		orphan_hook_fn = raidkon_exec_lookup_method(process->ce, "onOrphanPipesReleased");
		if (orphan_hook_fn) {
			zend_call_known_function(
				orphan_hook_fn,
				process,
				process->ce,
				NULL,
				0,
				NULL,
				NULL
			);
		}
	}
}

static void raidkon_exec_finalize_orphaned_process(zend_object *process)
{
	raidkon_unified_exec_orphan_hooks_only(process);

	if (raidkon_exec_php_bridge_eval_is_active()) {
		raidkon_unified_process_resource_defer_handler_release(process);
		return;
	}

	{
		zval args[1], ret;
		ZVAL_OBJ(&args[0], process);
		raidkon_exec_call_user("raidkon\\unified\\polyfill\\exec\\releaseProcessHandler", args, 1, &ret);
		zval_ptr_dtor(&ret);
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_orphan_registry_retain, 0, 2, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, process, ExecuteProcessInterface, 0)
	ZEND_ARG_ARRAY_INFO(0, pipeStreams, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcPipeOrphanRegistry, retain)
{
	zend_object *process;
	zval *pipe_streams;
	zval entry, open, *stream_zv;
	zend_ulong sid;
	zend_long pid;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJ_OF_CLASS(process, raidkon_unified_exec_execute_process_interface_ce)
		Z_PARAM_ARRAY(pipe_streams)
	ZEND_PARSE_PARAMETERS_END();

	array_init(&open);
	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(pipe_streams), stream_zv) {
		zval closed_ret;
		zend_function *is_closed_fn;
		if (Z_TYPE_P(stream_zv) != IS_OBJECT) {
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
		if (Z_TYPE(closed_ret) == IS_TRUE) {
			zval_ptr_dtor(&closed_ret);
			continue;
		}
		zval_ptr_dtor(&closed_ret);
		sid = (zend_ulong) Z_OBJ_HANDLE_P(stream_zv);
		{
			zval stream_copy;
			/*
			 * The registry outlives the retain() call. Borrowing stream_zv
			 * here leaves a dangling object when the caller's pipeStreams
			 * array is destroyed on return.
			 */
			ZVAL_COPY(&stream_copy, stream_zv);
			add_index_zval(&open, (zend_long) sid, &stream_copy);
		}
	} ZEND_HASH_FOREACH_END();

	if (zend_hash_num_elements(Z_ARRVAL(open)) == 0) {
		/* defer onOrphanPipesReleased/detach until post-eval (open=0 armOrphan SIGSEGV). */
		if (!raidkon_exec_php_bridge_eval_is_active()) {
			raidkon_unified_exec_orphan_hooks_only(process);
		}
		zval_ptr_dtor(&open);
		return;
	}

	pid = (zend_long) process->handle;
	array_init(&entry);
	add_assoc_object(&entry, "process", process);
	add_assoc_zval(&entry, "open", &open);
	zend_hash_index_update(&raidkon_exec_orphan_registry, (zend_ulong) pid, &entry);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_exec_orphan_registry_notify, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, stream, StreamInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(ProcPipeOrphanRegistry, notifyPipeClosed)
{
	zend_object *stream;
	zend_long sid;
	zval *entry;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJ_OF_CLASS(stream, raidkon_exec_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	sid = (zend_long) stream->handle;
	ZEND_HASH_FOREACH_PTR(&raidkon_exec_orphan_registry, entry) {
		zval *open = zend_hash_str_find(Z_ARRVAL_P(entry), "open", sizeof("open") - 1);

		if (!open || Z_TYPE_P(open) != IS_ARRAY || !zend_hash_index_exists(Z_ARRVAL_P(open), (zend_ulong) sid)) {
			continue;
		}

		zend_hash_index_del(Z_ARRVAL_P(open), (zend_ulong) sid);
		if (zend_hash_num_elements(Z_ARRVAL_P(open)) == 0) {
			zval *process_zv = zend_hash_str_find(Z_ARRVAL_P(entry), "process", sizeof("process") - 1);
			zend_ulong entry_pid = 0;

			if (process_zv && Z_TYPE_P(process_zv) == IS_OBJECT) {
				entry_pid = (zend_ulong) Z_OBJ_HANDLE_P(process_zv);
				raidkon_unified_exec_orphan_hooks_only(Z_OBJ_P(process_zv));
				raidkon_unified_process_resource_defer_handler_release(Z_OBJ_P(process_zv));
			}
			if (entry_pid) {
				zend_hash_index_del(&raidkon_exec_orphan_registry, entry_pid);
			}
		}
		return;
	} ZEND_HASH_FOREACH_END();
}

static const zend_function_entry raidkon_exec_orphan_registry_methods[] = {
	PHP_ME(ProcPipeOrphanRegistry, retain, arginfo_raidkon_exec_orphan_registry_retain, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(ProcPipeOrphanRegistry, notifyPipeClosed, arginfo_raidkon_exec_orphan_registry_notify, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_exec_polyfill_aux_minit(void)
{
	uint32_t iface_count;
	zend_class_entry *ifaces[3];

	raidkon_exec_native_backed_proc_iface_ce = raidkon_exec_lookup_class(
		"raidkon\\unified\\polyfill\\exec\\interfaces\\NativeBackedProcInterface"
	);
	raidkon_exec_orphan_release_hook_iface_ce = raidkon_exec_lookup_class(
		"raidkon\\unified\\polyfill\\exec\\interfaces\\OrphanReleaseHookInterface"
	);
	raidkon_exec_stream_interface_ce = raidkon_unified_stream_interface_ce;

	zend_hash_init(&raidkon_exec_popen_registry, 8, NULL, ZVAL_PTR_DTOR, 0);
	zend_hash_init(&raidkon_exec_orphan_registry, 4, NULL, ZVAL_PTR_DTOR, 0);

	raidkon_unified_exec_native_proc_handle_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\polyfill\\exec\\NativeProcHandle",
		raidkon_exec_native_proc_handle_methods
	);
	raidkon_unified_exec_native_proc_handle_ce->ce_flags |= ZEND_ACC_READONLY;
	zend_declare_property_null(
		raidkon_unified_exec_native_proc_handle_ce,
		"native",
		sizeof("native") - 1,
		ZEND_ACC_PUBLIC
	);
	if (raidkon_unified_exec_process_handle_interface_ce) {
		zend_class_implements(raidkon_unified_exec_native_proc_handle_ce, 1, raidkon_unified_exec_process_handle_interface_ce);
	}

	raidkon_unified_exec_native_proxy_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\polyfill\\exec\\NativeProxy",
		raidkon_exec_native_proxy_methods
	);
	raidkon_unified_exec_native_proxy_ce->ce_flags |= ZEND_ACC_READONLY;
	zend_declare_property_null(
		raidkon_unified_exec_native_proxy_ce,
		"native",
		sizeof("native") - 1,
		ZEND_ACC_PUBLIC
	);
	zend_declare_property_null(
		raidkon_unified_exec_native_proxy_ce,
		"pipes",
		sizeof("pipes") - 1,
		ZEND_ACC_PUBLIC
	);
	iface_count = 0;
	if (raidkon_unified_exec_execute_process_interface_ce) {
		ifaces[iface_count++] = raidkon_unified_exec_execute_process_interface_ce;
	}
	if (raidkon_exec_native_backed_proc_iface_ce) {
		ifaces[iface_count++] = raidkon_exec_native_backed_proc_iface_ce;
	}
	if (raidkon_unified_exec_base_process_interface_ce) {
		ifaces[iface_count++] = raidkon_unified_exec_base_process_interface_ce;
	}
	if (iface_count == 3) {
		zend_class_implements(raidkon_unified_exec_native_proxy_ce, 3, ifaces[0], ifaces[1], ifaces[2]);
	} else if (iface_count == 2) {
		zend_class_implements(raidkon_unified_exec_native_proxy_ce, 2, ifaces[0], ifaces[1]);
	} else if (iface_count == 1) {
		zend_class_implements(raidkon_unified_exec_native_proxy_ce, 1, ifaces[0]);
	}

	raidkon_unified_exec_popen_registry_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\polyfill\\exec\\PopenRegistry",
		raidkon_exec_popen_registry_methods
	);

	raidkon_unified_exec_proc_pipe_orphan_registry_ce = raidkon_exec_register_final_class(
		"raidkon\\unified\\polyfill\\exec\\ProcPipeOrphanRegistry",
		raidkon_exec_orphan_registry_methods
	);
}

void raidkon_unified_exec_polyfill_aux_mshutdown(void)
{
	zend_hash_destroy(&raidkon_exec_popen_registry);
	zend_hash_destroy(&raidkon_exec_orphan_registry);
}

static void raidkon_exec_popen_registry_close_all(void)
{
	zend_ulong num_key;
	zend_object *process;
	zval close_ret;

	ZEND_HASH_FOREACH_NUM_KEY_PTR(&raidkon_exec_popen_registry, num_key, process) {
		if (!process) {
			continue;
		}
		zend_call_known_function(
			zend_hash_str_find_ptr(&process->ce->function_table, "close", sizeof("close") - 1),
			process,
			process->ce,
			&close_ret,
			0,
			NULL,
			NULL
		);
		zval_ptr_dtor(&close_ret);
	} ZEND_HASH_FOREACH_END();
	raidkon_exec_drain_deferred_php_shutdowns();
}

void raidkon_unified_exec_polyfill_aux_rshutdown(void)
{
	raidkon_exec_popen_registry_close_all();
	zend_hash_clean(&raidkon_exec_popen_registry);
	zend_hash_clean(&raidkon_exec_orphan_registry);
}
