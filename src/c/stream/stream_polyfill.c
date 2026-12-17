#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_enum.h"
#include "main/php_streams.h"
#include "main/php_network.h"
#include "stream_classes.h"
#include "stream_interfaces.h"
#include "stream_enums.h"
#include "stream_internal.h"
#include "stream_ops.h"
#include "stream_manifest.h"
#include "../spl/exceptions.h"
#include "../exec/exec_helpers.h"

#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <poll.h>
#include <dlfcn.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>

#define RAIDKON_STREAM_OVERRIDE_ORIG_EXTERN(name) extern zif_handler raidkon_unified_orig_##name;
RAIDKON_UNIFIED_STREAM_MANIFEST_FUNCS(RAIDKON_STREAM_OVERRIDE_ORIG_EXTERN)
#undef RAIDKON_STREAM_OVERRIDE_ORIG_EXTERN

#if defined(__GNUC__)
extern void rcg_embed_stream_select_force_reset(void) __attribute__((weak));
extern void rcg_embed_run_deferred_bridge_flushes(void) __attribute__((weak));
#endif

static bool raidkon_stream_watch_has_unified_io(zval *read, zval *write, zval *except);
static bool raidkon_stream_watch_all_native(zval *read, zval *write, zval *except);
static bool raidkon_stream_watch_all_native_backed_unified(zval *read, zval *write, zval *except);
static bool raidkon_stream_has_watch_streams(zval *read, zval *write, zval *except);
static double raidkon_stream_now_seconds(void);
static php_stream *raidkon_stream_from_zval(zval *zv);
static bool raidkon_unified_stream_zval_is_resource(zval *zv);
static php_stream *raidkon_stream_zval_php_stream(zval *zv);

zend_class_entry *raidkon_unified_resource_stream_ce;
zend_class_entry *raidkon_unified_proxy_native_stream_ce;
zend_class_entry *raidkon_unified_directory_proxy_stream_ce;
static zend_class_entry *raidkon_unified_user_proxy_stream_ce;

static zend_class_entry *raidkon_unified_user_proxy_stream_ce_lookup(void)
{
	if (!raidkon_unified_user_proxy_stream_ce) {
		raidkon_unified_user_proxy_stream_ce = raidkon_exec_lookup_class("raidkon\\unified\\stream\\ProxyStream");
	}

	return raidkon_unified_user_proxy_stream_ce;
}
zend_class_entry *raidkon_unified_stream_wrapper_ce;
zend_class_entry *raidkon_unified_stream_native_class_ce;

static zend_class_entry *raidkon_stream_lookup_class(const char *name)
{
	zend_string *zs = zend_string_init(name, strlen(name), 0);
	zend_class_entry *ce = zend_lookup_class(zs);
	zend_string_release(zs);

	return ce;
}

static int raidkon_stream_select_depth_local = 0;

static void raidkon_stream_embed_reset_deferred_proc_cache(void);

static bool raidkon_unified_owner_is_resource_stream(zend_object *owner)
{
	return raidkon_unified_resource_stream_ce
		&& instanceof_function(owner->ce, raidkon_unified_resource_stream_ce);
}

static bool raidkon_unified_cached_unified_alive(zval *unified)
{
	php_stream *stream = NULL;

	if (!raidkon_unified_stream_zval_is_resource(unified)) {
		return 0;
	}

	if (Z_TYPE_P(unified) == IS_RESOURCE) {
		php_stream_from_zval_no_verify(stream, unified);
	} else {
		stream = (php_stream *) zend_fetch_resource2_ex(
			unified,
			"stream",
			php_file_le_stream(),
			php_file_le_pstream()
		);
	}

	return stream != NULL;
}

static bool raidkon_unified_owner_peek_unified(zend_object *owner, zval *return_value)
{
	zval ret, arg1, arg2;

	if (!owner) {
		return 0;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		owner,
		owner->ce,
		NULL,
		"peekUnifiedResource",
		sizeof("peekUnifiedResource") - 1,
		&ret,
		0,
		&arg1,
		&arg2
	);
	if (Z_TYPE(ret) != IS_RESOURCE && !raidkon_unified_stream_zval_is_resource(&ret)) {
		zval_ptr_dtor(&ret);
		return 0;
	}

	if (!raidkon_unified_cached_unified_alive(&ret)) {
		zval_ptr_dtor(&ret);
		return 0;
	}

	ZVAL_COPY(return_value, &ret);
	zval_ptr_dtor(&ret);

	return 1;
}

static void raidkon_unified_owner_remember_unified(zend_object *owner, zval *unified)
{
	zval ret, arg1, arg2;

	if (!owner || !unified || !raidkon_unified_stream_zval_is_resource(unified)) {
		return;
	}

	ZVAL_COPY(&arg1, unified);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		owner,
		owner->ce,
		NULL,
		"rememberUnifiedResource",
		sizeof("rememberUnifiedResource") - 1,
		&ret,
		1,
		&arg1,
		&arg2
	);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&arg1);
}

static bool raidkon_stream_select_depth_active(void)
{
	return raidkon_stream_select_depth_local > 0;
}

bool raidkon_unified_stream_select_depth_active(void)
{
	return raidkon_stream_select_depth_local > 0;
}

static void raidkon_stream_select_rs_pins_release(void);
static void raidkon_stream_select_handler_pin_add(zend_object *handler);
static void raidkon_stream_select_pin_all_embed_proc_handlers(void);

static void raidkon_stream_select_depth_leave_pins_if_zero(void)
{
	if (raidkon_stream_select_depth_local == 0) {
		raidkon_stream_select_rs_pins_release();
	}
}

static void raidkon_stream_select_depth_decrement_raw(void)
{
	if (raidkon_stream_select_depth_local > 0) {
		raidkon_stream_select_depth_local--;
	}
	raidkon_stream_select_depth_leave_pins_if_zero();
}

static void raidkon_stream_embed_select_depth_ex(bool enter, bool pre_relay)
{
	if (enter) {
		if (raidkon_stream_select_depth_local == 0) {
			raidkon_stream_embed_reset_deferred_proc_cache();
			zend_class_entry *embed_executer_ce;
			zval ret;
			const char *enter_method = pre_relay ? "enterStreamSelectPreRelay" : "enterStreamSelect";

			embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
			if (embed_executer_ce
				&& raidkon_exec_call_static(embed_executer_ce, enter_method, NULL, 0, &ret) == SUCCESS) {
				zval_ptr_dtor(&ret);
			} else if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
				fprintf(stderr, "[embed] %s call ce=%p ex=%d\n",
					enter_method, (void *) embed_executer_ce, EG(exception) ? 1 : 0);
				fflush(stderr);
			}
			return;
		}
		raidkon_stream_select_depth_local++;
		return;
	}

	if (raidkon_stream_select_depth_local <= 0) {
		return;
	}
	if (raidkon_stream_select_depth_local == 1) {
		zend_class_entry *embed_executer_ce;
		zval ret;

		embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
		if (embed_executer_ce
			&& raidkon_exec_call_static(embed_executer_ce, "leaveStreamSelect", NULL, 0, &ret) == SUCCESS) {
			zval_ptr_dtor(&ret);
		}
		return;
	}
	raidkon_stream_select_depth_local--;
}

static void raidkon_stream_embed_select_depth(bool enter)
{
	raidkon_stream_embed_select_depth_ex(enter, false);
}

static bool raidkon_stream_is_embed_host(void)
{
	const char *embed = getenv("EMBED_UFSR_PATH");

	return embed && embed[0] != '\0';
}

void raidkon_unified_stream_embed_pump_proc_pipes(void)
{
	zend_class_entry *embed_proc_pipe_ce;
	zval ret;

	if (!raidkon_stream_is_embed_host() || raidkon_stream_select_depth_local > 0) {
		return;
	}

	embed_proc_pipe_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\stream\\EmbedProcPipeResource");
	if (!embed_proc_pipe_ce) {
		return;
	}

	if (raidkon_exec_call_static(embed_proc_pipe_ce, "pumpAll", NULL, 0, &ret) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
}

static void raidkon_stream_embed_pump_proc_pipe_method(const char *method, size_t method_len, bool allow_during_select)
{
	zend_class_entry *embed_proc_pipe_ce;
	zval ret;

	if (!raidkon_stream_is_embed_host()) {
		return;
	}
	if (!allow_during_select && raidkon_stream_select_depth_local > 0) {
		return;
	}

	embed_proc_pipe_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\stream\\EmbedProcPipeResource");
	if (!embed_proc_pipe_ce) {
		return;
	}

	if (raidkon_exec_call_static(embed_proc_pipe_ce, method, NULL, 0, &ret) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
}

void raidkon_unified_stream_embed_pump_stdin_relays(void)
{
	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] pumpStdinRelays c_depth=%d\n", raidkon_stream_select_depth_local);
		fflush(stderr);
	}
	raidkon_stream_embed_pump_proc_pipe_method(
		"pumpStdinRelays",
		sizeof("pumpStdinRelays") - 1,
		true
	);
}

static void raidkon_stream_embed_clear_php_select_depth_for_host_calls(void)
{
	zend_class_entry *embed_executer_ce;
	zval ret;

	if (!raidkon_stream_is_embed_host()) {
		return;
	}

	embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	if (!embed_executer_ce) {
		return;
	}

	if (raidkon_exec_call_static(
			embed_executer_ce,
			"clearStreamSelectPhpDepthForHostCalls",
			NULL,
			0,
			&ret
		) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
}

/** defer_relay_leave: keep C select depth for post-ready-write stdin relay. */
static void raidkon_stream_embed_finish_embed_select_guard(bool *embed_select_guard, bool defer_relay_leave)
{
	if (!embed_select_guard || !*embed_select_guard) {
		return;
	}

	raidkon_stream_embed_clear_php_select_depth_for_host_calls();
	if (!defer_relay_leave) {
		raidkon_stream_embed_select_depth(false);
		*embed_select_guard = 0;
	}
}

void raidkon_unified_stream_embed_leave_select_after_stdin_write(void)
{
	if (raidkon_stream_select_depth_local <= 0) {
		return;
	}

	raidkon_stream_embed_select_depth(false);
}

void raidkon_unified_stream_embed_pump_stdout_stderr_relays(void)
{
	raidkon_stream_embed_pump_proc_pipe_method(
		"pumpStdoutStderrRelays",
		sizeof("pumpStdoutStderrRelays") - 1,
		true
	);
}

void raidkon_unified_stream_embed_pump_stdout_stderr_relays_post_poll_wake(void)
{
	raidkon_stream_embed_pump_proc_pipe_method(
		"pumpStdoutStderrRelaysPostPollWake",
		sizeof("pumpStdoutStderrRelaysPostPollWake") - 1,
		true
	);
}

void raidkon_unified_stream_embed_pump_stdout_stderr_relays_until_drained(void)
{
	raidkon_stream_embed_pump_proc_pipe_method(
		"pumpStdoutStderrRelaysUntilDrained",
		sizeof("pumpStdoutStderrRelaysUntilDrained") - 1,
		true
	);
}

void raidkon_unified_stream_embed_notify_proc_stream_user_closed(zend_object *proc_stream)
{
	zend_class_entry *embed_proc_pipe_ce;
	zval args[1], ret;

	if (!raidkon_stream_is_embed_host() || !proc_stream) {
		return;
	}

	embed_proc_pipe_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\stream\\EmbedProcPipeResource");
	if (!embed_proc_pipe_ce) {
		return;
	}

	ZVAL_OBJ_COPY(&args[0], proc_stream);
	if (raidkon_exec_call_static(
		embed_proc_pipe_ce,
		"notifyProcStreamUserClosed",
		args,
		1,
		&ret
	) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
	zval_ptr_dtor(&args[0]);
}

void raidkon_unified_stream_embed_deliver_deferred_on_stdout_read(void)
{
	zend_class_entry *embed_executer_ce;
	zval ret;

	if (!raidkon_stream_is_embed_host()) {
		return;
	}

	embed_executer_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	if (!embed_executer_ce) {
		return;
	}

	if (raidkon_exec_call_static(embed_executer_ce, "deliverDeferredOnStdoutRead", NULL, 0, &ret) == SUCCESS) {
		zval_ptr_dtor(&ret);
	}
}

static bool raidkon_stream_use_embed_select_path(zval *read, zval *write, zval *except)
{
	if (!raidkon_stream_has_watch_streams(read, write, except)) {
		return false;
	}

	if (raidkon_stream_watch_has_unified_io(read, write, except)) {
		return true;
	}

	if (raidkon_stream_watch_all_native_backed_unified(read, write, except)) {
		return true;
	}

	/* Embed host: unified proc pipes and bridge fds — but not native OS popen/proc pipes. */
	if (raidkon_stream_is_embed_host()
		&& !raidkon_stream_watch_all_native(read, write, except)) {
		return true;
	}

	return false;
}

static int raidkon_stream_embed_deferred_proc_cache = -1;

static void raidkon_stream_embed_reset_deferred_proc_cache(void)
{
	raidkon_stream_embed_deferred_proc_cache = -1;
}

void raidkon_unified_stream_select_embed_force_reset(void)
{
	raidkon_stream_select_depth_local = 0;
	raidkon_stream_select_rs_pins_release();
	raidkon_stream_embed_reset_deferred_proc_cache();
}

int32_t rcg_embed_stream_select_depth(void)
{
	return (int32_t) raidkon_stream_select_depth_local;
}

void rcg_embed_stream_select_force_reset(void)
{
	raidkon_unified_stream_select_embed_force_reset();
}

void rcg_embed_stream_select_enter_pre_relay(void)
{
	if (raidkon_stream_select_depth_local == 0) {
		raidkon_stream_select_pin_all_embed_proc_handlers();
	}
	raidkon_stream_select_depth_local++;
}

void rcg_embed_stream_select_leave_pre_relay(void)
{
	if (raidkon_stream_select_depth_local > 0) {
		raidkon_stream_select_depth_local--;
	}
	if (raidkon_stream_select_depth_local == 0) {
		raidkon_stream_select_rs_pins_release();
		raidkon_stream_embed_reset_deferred_proc_cache();
	}
}

void rcg_embed_stream_select_enter(void)
{
	rcg_embed_stream_select_enter_pre_relay();
}

void rcg_embed_stream_select_leave(void)
{
	rcg_embed_stream_select_leave_pre_relay();
}

static bool raidkon_stream_embed_has_deferred_proc_local(void)
{
	static zend_class_entry *embed_executer_ce = NULL;
	zend_function *fn;
	zval ret;

	if (raidkon_stream_embed_deferred_proc_cache >= 0) {
		return raidkon_stream_embed_deferred_proc_cache != 0;
	}

	if (!raidkon_stream_is_embed_host()) {
		raidkon_stream_embed_deferred_proc_cache = 0;

		return false;
	}

	if (!embed_executer_ce) {
		embed_executer_ce = raidkon_stream_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
	}
	if (!embed_executer_ce) {
		raidkon_stream_embed_deferred_proc_cache = 0;

		return false;
	}

	fn = zend_hash_str_find_ptr(
		&embed_executer_ce->function_table,
		"hasAnyDeferredCommandStarts",
		sizeof("hasAnyDeferredCommandStarts") - 1
	);
	if (!fn) {
		raidkon_stream_embed_deferred_proc_cache = 0;

		return false;
	}

	zend_call_known_function(fn, NULL, embed_executer_ce, &ret, 0, NULL, NULL);
	if (Z_TYPE(ret) == IS_TRUE) {
		zval_ptr_dtor(&ret);
		raidkon_stream_embed_deferred_proc_cache = 1;

		return true;
	}
	zval_ptr_dtor(&ret);
	raidkon_stream_embed_deferred_proc_cache = 0;

	return false;
}

bool raidkon_unified_stream_embed_has_deferred_proc(void)
{
	return raidkon_stream_embed_has_deferred_proc_local();
}

static zend_result raidkon_stream_call_user(const char *fqfn, zval *ret, uint32_t argc, zval *args)
{
	zval func;

	ZVAL_STRING(&func, fqfn);
	if (call_user_function(EG(function_table), NULL, &func, ret, argc, args) == FAILURE) {
		zval_ptr_dtor(&func);
		return FAILURE;
	}
	zval_ptr_dtor(&func);

	return SUCCESS;
}

static zend_result raidkon_stream_call_php(const char *name, zval *ret, uint32_t argc, zval *args)
{
	zval func;

	ZVAL_STRING(&func, name);
	if (call_user_function(EG(function_table), NULL, &func, ret, argc, args) == FAILURE) {
		zval_ptr_dtor(&func);
		return FAILURE;
	}
	zval_ptr_dtor(&func);

	return SUCCESS;
}

static bool raidkon_stream_is_php_stream_handle(zval *handle)
{
	if (Z_TYPE_P(handle) == IS_RESOURCE) {
		return 1;
	}

	if (Z_TYPE_P(handle) == IS_OBJECT) {
		zend_class_entry *resource_ce = raidkon_stream_lookup_class("Resource");

		if (resource_ce && instanceof_function(Z_OBJCE_P(handle), resource_ce)) {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_unified_stream_zval_is_resource(zval *zv)
{
	return Z_TYPE_P(zv) == IS_RESOURCE || raidkon_stream_is_php_stream_handle(zv);
}

static int raidkon_stream_flock_flags(zval *operation)
{
	zval *value;

	if (Z_TYPE_P(operation) != IS_OBJECT) {
		return 0;
	}

	value = zend_enum_fetch_case_value(Z_OBJ_P(operation));
	if (!value || Z_TYPE_P(value) != IS_STRING) {
		return 0;
	}

	if (zend_string_equals_literal(Z_STR_P(value), "shared")) {
		return LOCK_SH;
	}
	if (zend_string_equals_literal(Z_STR_P(value), "exclusive")) {
		return LOCK_EX;
	}
	if (zend_string_equals_literal(Z_STR_P(value), "shared_non_blocking")) {
		return LOCK_SH | LOCK_NB;
	}
	if (zend_string_equals_literal(Z_STR_P(value), "exclusive_non_blocking")) {
		return LOCK_EX | LOCK_NB;
	}

	return 0;
}

/* --- DirectoryProxyStream --- */

typedef struct {
	zval directory;
	zend_object std;
} raidkon_directory_proxy_object;

static zend_object_handlers raidkon_directory_proxy_handlers;

static inline raidkon_directory_proxy_object *raidkon_directory_proxy_from_obj(zend_object *obj)
{
	return (raidkon_directory_proxy_object *)((char *)obj - XtOffsetOf(raidkon_directory_proxy_object, std));
}

static void raidkon_directory_proxy_free_obj(zend_object *object)
{
	raidkon_directory_proxy_object *intern = raidkon_directory_proxy_from_obj(object);

	zval_ptr_dtor(&intern->directory);
	zend_object_std_dtor(object);
}

static zend_object *raidkon_directory_proxy_create_obj(zend_class_entry *ce)
{
	raidkon_directory_proxy_object *intern = zend_object_alloc(sizeof(raidkon_directory_proxy_object), ce);

	zend_object_std_init(&intern->std, ce);
	object_properties_init(&intern->std, ce);
	intern->std.handlers = &raidkon_directory_proxy_handlers;
	ZVAL_UNDEF(&intern->directory);

	return &intern->std;
}

static void raidkon_directory_proxy_call(
	raidkon_directory_proxy_object *intern,
	const char *method,
	zval *ret,
	uint32_t argc,
	zval *arg1,
	zval *arg2
)
{
	zend_call_method(
		Z_OBJ(intern->directory),
		Z_OBJCE(intern->directory),
		NULL,
		method,
		strlen(method),
		ret,
		argc,
		argc > 0 ? arg1 : NULL,
		argc > 1 ? arg2 : NULL
	);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_directory_proxy_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, directory, raidkon\\unified\\polyfill\\stream\\interfaces\\DirectoryStreamInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_directory_proxy_of, 0, 1, raidkon\\unified\\polyfill\\stream\\DirectoryProxyStream, 0)
	ZEND_ARG_OBJ_INFO(0, directory, raidkon\\unified\\polyfill\\stream\\interfaces\\DirectoryStreamInterface, 0)
ZEND_END_ARG_INFO()

static PHP_METHOD(DirectoryProxyStream, __construct)
{
	zval *directory;
	raidkon_directory_proxy_object *intern = raidkon_directory_proxy_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(directory, raidkon_unified_polyfill_directory_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->directory, directory);
}

static PHP_METHOD(DirectoryProxyStream, of)
{
	zval *directory, obj_zv;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(directory, raidkon_unified_polyfill_directory_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&obj_zv, raidkon_unified_directory_proxy_stream_ce);
	obj = Z_OBJ(obj_zv);
	ZVAL_COPY(&raidkon_directory_proxy_from_obj(obj)->directory, directory);
	RETURN_OBJ(obj);
}

#define RAIDKON_DIRECTORY_PROXY_FORWARD(method) \
static PHP_METHOD(DirectoryProxyStream, method) \
{ \
	raidkon_directory_proxy_object *intern = raidkon_directory_proxy_from_obj(Z_OBJ_P(getThis())); \
	zval ret, arg1, arg2; \
	ZVAL_UNDEF(&arg1); \
	ZVAL_UNDEF(&arg2); \
	raidkon_directory_proxy_call(intern, #method, &ret, 0, &arg1, &arg2); \
	if (Z_TYPE(ret) == IS_OBJECT) { \
		RETVAL_COPY_VALUE(&ret); \
	} else if (Z_TYPE(ret) == IS_STRING) { \
		RETVAL_COPY_VALUE(&ret); \
	} else if (Z_TYPE(ret) == IS_TRUE || Z_TYPE(ret) == IS_FALSE) { \
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE); \
	} else if (Z_TYPE(ret) == IS_NULL) { \
		RETURN_NULL(); \
	} else { \
		zval_ptr_dtor(&ret); \
		RETURN_NULL(); \
	} \
}

RAIDKON_DIRECTORY_PROXY_FORWARD(getStreamType)
RAIDKON_DIRECTORY_PROXY_FORWARD(close)
RAIDKON_DIRECTORY_PROXY_FORWARD(isClosed)
RAIDKON_DIRECTORY_PROXY_FORWARD(shouldCloseHandlerWhenResourceCloses)
RAIDKON_DIRECTORY_PROXY_FORWARD(getWrapperType)
RAIDKON_DIRECTORY_PROXY_FORWARD(getWrapperData)
RAIDKON_DIRECTORY_PROXY_FORWARD(getUri)
RAIDKON_DIRECTORY_PROXY_FORWARD(getMediaType)
RAIDKON_DIRECTORY_PROXY_FORWARD(rewindDirectory)
RAIDKON_DIRECTORY_PROXY_FORWARD(eof)

static PHP_METHOD(DirectoryProxyStream, readEntry)
{
	raidkon_directory_proxy_object *intern = raidkon_directory_proxy_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_directory_proxy_call(intern, "readEntry", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_STRING || Z_TYPE(ret) == IS_FALSE) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_FALSE;
	}
}

/* --- ProxyNativeStream --- */

typedef struct {
	zval stream;
	zend_object std;
} raidkon_proxy_native_object;

static zend_object_handlers raidkon_proxy_native_handlers;

static inline raidkon_proxy_native_object *raidkon_proxy_native_from_obj(zend_object *obj)
{
	return (raidkon_proxy_native_object *)((char *)obj - XtOffsetOf(raidkon_proxy_native_object, std));
}

static void raidkon_proxy_native_free_obj(zend_object *object)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(object);

	zval_ptr_dtor(&intern->stream);
	zend_object_std_dtor(object);
}

static zend_object *raidkon_proxy_native_create_obj(zend_class_entry *ce)
{
	raidkon_proxy_native_object *intern = zend_object_alloc(sizeof(raidkon_proxy_native_object), ce);

	zend_object_std_init(&intern->std, ce);
	object_properties_init(&intern->std, ce);
	intern->std.handlers = &raidkon_proxy_native_handlers;
	ZVAL_UNDEF(&intern->stream);

	return &intern->std;
}

static void raidkon_proxy_native_call_core(
	raidkon_proxy_native_object *intern,
	const char *method,
	zval *ret,
	uint32_t argc,
	zval *arg1,
	zval *arg2
)
{
	zend_call_method(
		Z_OBJ(intern->stream),
		Z_OBJCE(intern->stream),
		NULL,
		method,
		strlen(method),
		ret,
		argc,
		argc > 0 ? arg1 : NULL,
		argc > 1 ? arg2 : NULL
	);
}

static zval *raidkon_proxy_native_polyfill(raidkon_proxy_native_object *intern)
{
	if (Z_TYPE(intern->stream) == IS_OBJECT
		&& instanceof_function(Z_OBJCE(intern->stream), raidkon_unified_polyfill_stream_interface_ce)) {
		return &intern->stream;
	}

	return NULL;
}

static PHP_METHOD(ProxyNativeStream, __construct)
{
	zval *stream;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(stream, raidkon_unified_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->stream, stream);
}

static PHP_METHOD(ProxyNativeStream, of)
{
	zval *stream, obj_zv;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(stream, raidkon_unified_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&obj_zv, raidkon_unified_proxy_native_stream_ce);
	obj = Z_OBJ(obj_zv);
	ZVAL_COPY(&raidkon_proxy_native_from_obj(obj)->stream, stream);
	RETURN_OBJ_COPY(obj);
}

static PHP_METHOD(ProxyNativeStream, getStreamType)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval *polyfill = raidkon_proxy_native_polyfill(intern);
	zval ret, arg1, arg2;

	if (polyfill) {
		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "getStreamType", &ret, 0, &arg1, &arg2);
		if (Z_TYPE(ret) == IS_OBJECT) {
			RETVAL_COPY_VALUE(&ret);
			return;
		}
		zval_ptr_dtor(&ret);
	}

	zend_object *case_obj = zend_enum_get_case_cstr(raidkon_unified_stream_type_ce, "RaidkonUnified");
	if (case_obj) {
		RETURN_OBJ_COPY(case_obj);
	}
	RETURN_NULL();
}

static PHP_METHOD(ProxyNativeStream, close)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "close", &ret, 0, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

#define RAIDKON_PROXY_NATIVE_CORE_FORWARD(method) \
static PHP_METHOD(ProxyNativeStream, method) \
{ \
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis())); \
	zval ret, arg1, arg2; \
	ZVAL_UNDEF(&arg1); \
	ZVAL_UNDEF(&arg2); \
	raidkon_proxy_native_call_core(intern, #method, &ret, 0, &arg1, &arg2); \
	if (Z_TYPE(ret) == IS_OBJECT || Z_TYPE(ret) == IS_NULL) { \
		RETVAL_COPY_VALUE(&ret); \
	} else if (Z_TYPE(ret) == IS_STRING) { \
		RETVAL_COPY_VALUE(&ret); \
	} else if (Z_TYPE(ret) == IS_LONG) { \
		RETVAL_LONG(Z_LVAL(ret)); \
	} else if (Z_TYPE(ret) == IS_TRUE || Z_TYPE(ret) == IS_FALSE) { \
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE); \
	} else { \
		zval_ptr_dtor(&ret); \
		RETURN_NULL(); \
	} \
}

RAIDKON_PROXY_NATIVE_CORE_FORWARD(isClosed)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getUri)

static PHP_METHOD(ProxyNativeStream, read)
{
	zend_long length;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&arg1, length);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "read", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&arg1);
	if (Z_TYPE(ret) == IS_STRING) {
		RETVAL_COPY_VALUE(&ret);
		return;
	}
	zval_ptr_dtor(&ret);
	RETURN_EMPTY_STRING();
}

static PHP_METHOD(ProxyNativeStream, write)
{
	zend_string *data;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_STR_COPY(&arg1, data);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "write", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&arg1);
	if (Z_TYPE(ret) == IS_LONG) {
		zend_long written = Z_LVAL(ret);
		zval_ptr_dtor(&ret);
		if (written > 0
			&& Z_TYPE(intern->stream) == IS_OBJECT
			&& raidkon_unified_stream_handler_is_embed_os_proc_pipe_object(Z_OBJ(intern->stream))) {
			raidkon_unified_stream_embed_pump_stdin_relays();
		}
		RETURN_LONG(written);
	}
	zval_ptr_dtor(&ret);
	RETURN_LONG(0);
}

RAIDKON_PROXY_NATIVE_CORE_FORWARD(eof)
/* seek реализуется явно, а не макросом RAIDKON_PROXY_NATIVE_CORE_FORWARD:
 * тот объявляет метод без параметров и форвардит 0 аргументов. Для seek
 * это означало, что до ContentStream::seek доходил вызов без offset, и
 * любой fseek($h, $n) падал с ArgumentCountError «expects at least 1
 * argument, 0 given» (16 ошибок в guzzle-psr7/LimitStreamTest).
 *
 * whence имеет умолчание SEEK_SET — как в StreamInterface и в эталонных
 * реализациях ContentStream/ResourceStream/ProxyStream. */
static PHP_METHOD(ProxyNativeStream, seek)
{
	zend_long offset, whence = SEEK_SET;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(whence)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&arg1, offset);
	ZVAL_LONG(&arg2, whence);
	raidkon_proxy_native_call_core(intern, "seek", &ret, 2, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
		return;
	}
	zval_ptr_dtor(&ret);
	RETURN_LONG(-1);
}

RAIDKON_PROXY_NATIVE_CORE_FORWARD(tell)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getStat)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isReadable)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isWritable)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isSeekable)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isBinary)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isTimedOut)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isBlocking)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getUnreadBytes)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isReadableForSelect)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isWritableForSelect)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isExceptForSelect)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getReadTimeoutSeconds)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getReadTimeoutMicroseconds)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getChunkSize)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getReadBuffer)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(getWriteBuffer)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(supportsLock)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(unlock)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isTty)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(isLocal)

static PHP_METHOD(ProxyNativeStream, shouldCloseHandlerWhenResourceCloses)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval *polyfill = raidkon_proxy_native_polyfill(intern);
	zval ret, arg1, arg2;
	zend_function *fn;

	if (polyfill) {
		bool should_close;

		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "shouldCloseHandlerWhenResourceCloses", &ret, 0, &arg1, &arg2);
		should_close = Z_TYPE(ret) == IS_TRUE;
		zval_ptr_dtor(&ret);
		RETURN_BOOL(should_close);
	}

	if (Z_TYPE(intern->stream) == IS_OBJECT) {
		fn = zend_hash_str_find_ptr(
			&Z_OBJCE(intern->stream)->function_table,
			"shouldCloseHandlerWhenResourceCloses",
			sizeof("shouldCloseHandlerWhenResourceCloses") - 1
		);
		if (fn) {
			bool should_close;

			ZVAL_UNDEF(&arg1);
			ZVAL_UNDEF(&arg2);
			raidkon_proxy_native_call_core(intern, "shouldCloseHandlerWhenResourceCloses", &ret, 0, &arg1, &arg2);
			should_close = Z_TYPE(ret) == IS_TRUE;
			zval_ptr_dtor(&ret);
			RETURN_BOOL(should_close);
		}
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "isClosed", &ret, 0, &arg1, &arg2);
	{
		bool not_closed = Z_TYPE(ret) != IS_TRUE;
		zval_ptr_dtor(&ret);
		RETURN_BOOL(not_closed);
	}
}

static PHP_METHOD(ProxyNativeStream, getWrapperType)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval *polyfill = raidkon_proxy_native_polyfill(intern);
	zval ret, arg1, arg2;

	if (polyfill) {
		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "getWrapperType", &ret, 0, &arg1, &arg2);
		if (Z_TYPE(ret) == IS_STRING || Z_TYPE(ret) == IS_NULL) {
			RETVAL_COPY_VALUE(&ret);
			return;
		}
		zval_ptr_dtor(&ret);
	}

	RETURN_STRING("raidkon unified");
}

static PHP_METHOD(ProxyNativeStream, getWrapperData)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval *polyfill = raidkon_proxy_native_polyfill(intern);
	zval ret, arg1, arg2;

	if (polyfill) {
		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "getWrapperData", &ret, 0, &arg1, &arg2);
		RETVAL_COPY_VALUE(&ret);
		return;
	}

	RETURN_OBJ_COPY(Z_OBJ(intern->stream));
}

static PHP_METHOD(ProxyNativeStream, getMediaType)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval *polyfill = raidkon_proxy_native_polyfill(intern);
	zval ret, arg1, arg2;

	if (polyfill) {
		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "getMediaType", &ret, 0, &arg1, &arg2);
		if (Z_TYPE(ret) == IS_STRING || Z_TYPE(ret) == IS_NULL) {
			RETVAL_COPY_VALUE(&ret);
			return;
		}
		zval_ptr_dtor(&ret);
	}

	RETURN_NULL();
}

static PHP_METHOD(ProxyNativeStream, getMode)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval *polyfill = raidkon_proxy_native_polyfill(intern);
	zval ret, arg1, arg2, readable, writable;
	char mode[8];
	size_t len = 0;

	if (polyfill) {
		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "getMode", &ret, 0, &arg1, &arg2);
		if (Z_TYPE(ret) == IS_STRING) {
			RETVAL_COPY_VALUE(&ret);
			return;
		}
		zval_ptr_dtor(&ret);
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "isReadable", &readable, 0, &arg1, &arg2);
	raidkon_proxy_native_call_core(intern, "isWritable", &writable, 0, &arg1, &arg2);

	if (Z_TYPE(readable) == IS_TRUE && Z_TYPE(writable) == IS_TRUE) {
		memcpy(mode, "r+", 2);
		len = 2;
	} else if (Z_TYPE(writable) == IS_TRUE) {
		memcpy(mode, "w", 1);
		len = 1;
	} else {
		memcpy(mode, "r", 1);
		len = 1;
	}
	zval_ptr_dtor(&readable);
	zval_ptr_dtor(&writable);

	raidkon_proxy_native_call_core(intern, "isBinary", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_TRUE) {
		mode[len++] = 'b';
	}
	zval_ptr_dtor(&ret);
	mode[len] = '\0';

	RETURN_STRINGL(mode, len);
}

static PHP_METHOD(ProxyNativeStream, flush)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "flush", &ret, 0, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyNativeStream, setBlocking)
{
	bool blocking;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_BOOL(blocking)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&arg1, blocking);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "setBlocking", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyNativeStream, setReadTimeout)
{
	zend_long seconds, microseconds = 0;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(seconds)
		Z_PARAM_LONG(microseconds)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&arg1, seconds);
	ZVAL_LONG(&arg2, microseconds);
	raidkon_proxy_native_call_core(intern, "setReadTimeout", &ret, 2, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyNativeStream, setChunkSize)
{
	zend_long size;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&arg1, size);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "setChunkSize", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyNativeStream, setReadBuffer)
{
	zend_long size;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&arg1, size);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "setReadBuffer", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyNativeStream, setWriteBuffer)
{
	zend_long size;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_LONG(&arg1, size);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "setWriteBuffer", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyNativeStream, lock)
{
	zval *operation;
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(operation, raidkon_unified_stream_lock_operation_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&arg1, operation);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_native_call_core(intern, "lock", &ret, 1, &arg1, &arg2);
	{
		bool locked = Z_TYPE(ret) == IS_TRUE;
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&arg1);
		RETURN_BOOL(locked);
	}
}

static PHP_METHOD(ProxyNativeStream, getNativeResource)
{
	raidkon_proxy_native_object *intern = raidkon_proxy_native_from_obj(Z_OBJ_P(getThis()));
	zval create_args[1], create_ret;

	if (raidkon_unified_resource_stream_return_cached_unified(Z_OBJ_P(getThis()), return_value)) {
		return;
	}

	if (raidkon_unified_resource_stream_ce
		&& Z_TYPE(intern->stream) == IS_OBJECT
		&& instanceof_function(Z_OBJCE(intern->stream), raidkon_unified_resource_stream_ce)) {
		zval ret, arg1, arg2;

		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "getNativeResource", &ret, 0, &arg1, &arg2);
		RETVAL_COPY_VALUE(&ret);
		return;
	}

	ZVAL_OBJ(&create_args[0], Z_OBJ_P(getThis()));
	if (raidkon_stream_call_user(
		"raidkon\\unified\\polyfill\\stream\\createResource",
		&create_ret,
		1,
		create_args
	) == SUCCESS) {
		RETVAL_COPY_VALUE(&create_ret);
	} else {
		RETURN_NULL();
	}
}

/* --- ResourceStream --- */

typedef struct {
	zval rs;
	zval unified_resource;
	bool closed;
	bool user_proc_closed;
	zend_long read_timeout_seconds;
	zend_long read_timeout_microseconds;
	zend_long chunk_size;
	zend_long read_buffer;
	zend_long write_buffer;
	zend_object std;
} raidkon_resource_stream_object;

static zend_object_handlers raidkon_resource_stream_handlers;

static inline raidkon_resource_stream_object *raidkon_resource_stream_from_obj(zend_object *obj)
{
	return (raidkon_resource_stream_object *)((char *)obj - XtOffsetOf(raidkon_resource_stream_object, std));
}

static zend_object *raidkon_unified_stream_resolve_proxy_stream_rs(zend_object *handler)
{
	zval rv;
	zval *rs;
	zend_class_entry *proxy_stream_ce;

	if (!handler) {
		return NULL;
	}

	if (raidkon_unified_proxy_stream_ce && instanceof_function(handler->ce, raidkon_unified_proxy_stream_ce)) {
		zend_object *inner = raidkon_unified_proxy_stream_inner_handler(handler);

		if (inner) {
			return raidkon_unified_resource_stream_resolve_handler(inner);
		}

		return NULL;
	}

	proxy_stream_ce = raidkon_unified_user_proxy_stream_ce_lookup();
	if (!proxy_stream_ce || !instanceof_function(handler->ce, proxy_stream_ce)) {
		return NULL;
	}

	rs = zend_read_property(proxy_stream_ce, handler, "rs", 2, 1, &rv);
	if (!rs || Z_TYPE_P(rs) != IS_OBJECT) {
		return NULL;
	}

	return raidkon_unified_resource_stream_resolve_handler(Z_OBJ_P(rs));
}

zend_object *raidkon_unified_resource_stream_resolve_handler(zend_object *handler)
{
	raidkon_proxy_native_object *proxy;
	zend_object *resolved;

	if (!handler) {
		return NULL;
	}

	if (raidkon_unified_resource_stream_ce
		&& instanceof_function(handler->ce, raidkon_unified_resource_stream_ce)) {
		return handler;
	}

	resolved = raidkon_unified_stream_resolve_proxy_stream_rs(handler);
	if (resolved) {
		return resolved;
	}

	if (!raidkon_unified_proxy_native_stream_ce
		|| !instanceof_function(handler->ce, raidkon_unified_proxy_native_stream_ce)) {
		return NULL;
	}

	proxy = raidkon_proxy_native_from_obj(handler);
	if (Z_TYPE(proxy->stream) != IS_OBJECT) {
		return NULL;
	}

	return raidkon_unified_resource_stream_resolve_handler(Z_OBJ(proxy->stream));
}

static bool raidkon_unified_stream_class_has_get_mode(zend_class_entry *ce)
{
	return ce != NULL
		&& zend_hash_str_exists(&ce->function_table, "getMode", sizeof("getMode") - 1);
}

zend_object *raidkon_unified_stream_unwrap_proxy_handler(zend_object *handler)
{
	raidkon_proxy_native_object *proxy;
	zend_object *inner;

	if (!handler || !raidkon_unified_proxy_native_stream_ce
		|| !instanceof_function(handler->ce, raidkon_unified_proxy_native_stream_ce)
	) {
		return handler;
	}

	proxy = raidkon_proxy_native_from_obj(handler);
	if (Z_TYPE(proxy->stream) != IS_OBJECT) {
		return handler;
	}

	inner = Z_OBJ(proxy->stream);
	if (raidkon_unified_proxy_stream_ce
		&& instanceof_function(inner->ce, raidkon_unified_proxy_stream_ce)) {
		return handler;
	}

	if (!raidkon_unified_stream_class_has_get_mode(inner->ce)) {
		return handler;
	}

	return inner;
}

static zend_object *raidkon_unified_stream_cache_owner(zend_object *handler)
{
	zend_object *resolved;

	if (!handler) {
		return NULL;
	}

	resolved = raidkon_unified_resource_stream_resolve_handler(handler);
	if (resolved) {
		return resolved;
	}

	return handler;
}

int raidkon_unified_resource_stream_native_select_fd(zend_object *handler)
{
	raidkon_resource_stream_object *intern;
	php_stream *native;
	php_socket_t fd;

	handler = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!handler || !raidkon_unified_resource_stream_ce
		|| !instanceof_function(handler->ce, raidkon_unified_resource_stream_ce)) {
		return -1;
	}

	intern = raidkon_resource_stream_from_obj(handler);
	if (intern->closed || Z_TYPE(intern->rs) == IS_UNDEF) {
		return -1;
	}

	native = raidkon_unified_resource_stream_native_php_stream(handler);
	if (!native) {
		return -1;
	}

	if (php_stream_cast(native, PHP_STREAM_AS_FD_FOR_SELECT | PHP_STREAM_CAST_INTERNAL, (void *) &fd, 0) != SUCCESS) {
		return -1;
	}

	return (int) fd;
}

php_stream *raidkon_unified_resource_stream_native_php_stream(zend_object *handler)
{
	raidkon_resource_stream_object *intern;

	handler = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!handler || !raidkon_unified_resource_stream_ce
		|| !instanceof_function(handler->ce, raidkon_unified_resource_stream_ce)) {
		return NULL;
	}

	intern = raidkon_resource_stream_from_obj(handler);
	if (intern->closed || Z_TYPE(intern->rs) == IS_UNDEF) {
		return NULL;
	}

	{
		php_stream *stream = NULL;

		php_stream_from_zval_no_verify(stream, &intern->rs);
		if (stream) {
			return stream;
		}
	}

	return (php_stream *) zend_fetch_resource2_ex(
		&intern->rs,
		"stream",
		php_file_le_stream(),
		php_file_le_pstream()
	);
}

static void raidkon_resource_stream_free_obj(zend_object *object)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(object);

	if (Z_TYPE(intern->unified_resource) != IS_UNDEF) {
		zval_ptr_dtor(&intern->unified_resource);
		ZVAL_UNDEF(&intern->unified_resource);
	}

	/* rs lifetime ends in ResourceStream::close(); never drop/fclose here. */
	zend_object_std_dtor(object);
}

static zend_object *raidkon_resource_stream_create_obj(zend_class_entry *ce)
{
	raidkon_resource_stream_object *intern = zend_object_alloc(sizeof(raidkon_resource_stream_object), ce);

	zend_object_std_init(&intern->std, ce);
	object_properties_init(&intern->std, ce);
	intern->std.handlers = &raidkon_resource_stream_handlers;
	ZVAL_UNDEF(&intern->rs);
	ZVAL_UNDEF(&intern->unified_resource);
	intern->closed = 0;
	intern->user_proc_closed = 0;
	intern->read_timeout_seconds = 0;
	intern->read_timeout_microseconds = 0;
	intern->chunk_size = 0;
	intern->read_buffer = 0;
	intern->write_buffer = 0;

	return &intern->std;
}

static void raidkon_stream_select_handler_pins_release_for(zend_object *handler);

static bool raidkon_resource_stream_is_closed(raidkon_resource_stream_object *intern)
{
	if (intern->closed) {
		return 1;
	}

	if (Z_TYPE(intern->rs) == IS_UNDEF || !raidkon_stream_is_php_stream_handle(&intern->rs)) {
		intern->closed = 1;
		return 1;
	}

	return 0;
}

static bool raidkon_resource_stream_meta_fetch(raidkon_resource_stream_object *intern, zval *meta)
{
	zval args[1];

	if (raidkon_resource_stream_is_closed(intern)) {
		return 0;
	}

	ZVAL_UNDEF(meta);
	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("stream_get_meta_data", meta, 1, args) != SUCCESS
		|| Z_TYPE_P(meta) != IS_ARRAY) {
		zval_ptr_dtor(meta);
		zval_ptr_dtor(&args[0]);
		return 0;
	}
	zval_ptr_dtor(&args[0]);

	return 1;
}

static zend_string *raidkon_resource_stream_mode(raidkon_resource_stream_object *intern)
{
	zval meta;
	zend_string *mode;

	if (!raidkon_resource_stream_meta_fetch(intern, &meta)) {
		return zend_string_init("rb", 2, 0);
	}

	zval *mode_zv = zend_hash_str_find(Z_ARRVAL(meta), "mode", sizeof("mode") - 1);
	if (!mode_zv || Z_TYPE_P(mode_zv) != IS_STRING) {
		zval_ptr_dtor(&meta);
		return zend_string_init("rb", 2, 0);
	}

	mode = zend_string_copy(Z_STR_P(mode_zv));
	zval_ptr_dtor(&meta);

	return mode;
}

static bool raidkon_resource_stream_mode_allows_read(const char *mode)
{
	return strstr(mode, "r") != NULL || strstr(mode, "+") != NULL;
}

static bool raidkon_resource_stream_mode_allows_write(const char *mode)
{
	return strstr(mode, "w") != NULL
		|| strstr(mode, "a") != NULL
		|| strstr(mode, "x") != NULL
		|| strstr(mode, "c") != NULL
		|| strstr(mode, "+") != NULL;
}

static PHP_METHOD(ResourceStream, __construct)
{
	zval *rs;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(rs)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_stream_is_php_stream_handle(rs)) {
		zend_throw_exception(zend_ce_exception, "ResourceStream requires a PHP stream handle", 0);
		RETURN_THROWS();
	}

	ZVAL_COPY(&intern->rs, rs);
}

static PHP_METHOD(ResourceStream, of)
{
	zval *rs, obj_zv;
	zend_object *obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(rs)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&obj_zv, raidkon_unified_resource_stream_ce);
	obj = Z_OBJ(obj_zv);
	ZVAL_COPY(&raidkon_resource_stream_from_obj(obj)->rs, rs);
	RETURN_OBJ(obj);
}

static PHP_METHOD(ResourceStream, isPhpStreamHandle)
{
	zval *handle;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(handle)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_stream_is_php_stream_handle(handle));
}

static PHP_METHOD(ResourceStream, getStreamType)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta, from_args[1], from_ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		zend_object *case_obj = zend_enum_get_case_cstr(raidkon_unified_stream_type_ce, "Stdio");
		if (case_obj) {
			RETURN_OBJ_COPY(case_obj);
		}
		RETURN_NULL();
	}

	if (!raidkon_resource_stream_meta_fetch(intern, &meta)) {
		zend_object *case_obj = zend_enum_get_case_cstr(raidkon_unified_stream_type_ce, "Stdio");
		if (case_obj) {
			RETURN_OBJ_COPY(case_obj);
		}
		RETURN_NULL();
	}

	zval *type_zv = zend_hash_str_find(Z_ARRVAL(meta), "stream_type", sizeof("stream_type") - 1);
	zend_string *type = (type_zv && Z_TYPE_P(type_zv) == IS_STRING)
		? zend_string_copy(Z_STR_P(type_zv))
		: ZSTR_EMPTY_ALLOC();
	zval_ptr_dtor(&meta);

	ZVAL_STR(&from_args[0], type);
	if (raidkon_stream_call_user(
		"raidkon\\unified\\polyfill\\stream\\enums\\StreamType::fromMetaString",
		&from_ret,
		1,
		from_args
	) == SUCCESS && Z_TYPE(from_ret) == IS_OBJECT) {
		RETVAL_COPY_VALUE(&from_ret);
		return;
	}
	zval_ptr_dtor(&from_ret);

	zend_object *case_obj = zend_enum_get_case_cstr(raidkon_unified_stream_type_ce, "Stdio");
	if (case_obj) {
		RETURN_OBJ_COPY(case_obj);
	}
	RETURN_NULL();
}

static PHP_METHOD(ResourceStream, close)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zend_object *self = Z_OBJ_P(getThis());
	zval args[1], ret;

	if (intern->closed) {
		return;
	}

	intern->closed = 1;

	/* Embed proc pipe: drain relay + close bridge before fclose(native). */
	raidkon_unified_stream_embed_notify_proc_stream_user_closed(self);

	raidkon_unified_exec_notify_pipe_closed(self);

	if (Z_TYPE(intern->rs) != IS_UNDEF && raidkon_stream_is_php_stream_handle(&intern->rs)) {
		ZVAL_COPY(&args[0], &intern->rs);
		raidkon_stream_call_php("fclose", &ret, 1, args);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&args[0]);
		raidkon_stream_select_handler_pins_release_for(self);
		ZVAL_UNDEF(&intern->rs);
	}
}

void raidkon_unified_resource_stream_mark_embed_proc_user_closed(zend_object *handler)
{
	raidkon_resource_stream_object *intern;

	handler = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!handler) {
		return;
	}

	intern = raidkon_resource_stream_from_obj(handler);
	if (intern->user_proc_closed) {
		return;
	}

	intern->user_proc_closed = 1;

	/* Relay drain + bridge EOF; defer intern->closed until native fd teardown. */
	raidkon_unified_stream_embed_notify_proc_stream_user_closed(handler);
	raidkon_unified_exec_notify_pipe_closed(handler);
}

void raidkon_unified_resource_stream_mark_embed_proc_user_closed_embed_fclose(zend_object *handler)
{
	raidkon_resource_stream_object *intern;

	handler = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!handler) {
		return;
	}

	intern = raidkon_resource_stream_from_obj(handler);
	if (intern->user_proc_closed) {
		return;
	}

	intern->user_proc_closed = 1;

	/* User fclose after proc_close: embed orphan accounting, not ProcPipeOrphanRegistry. */
	raidkon_unified_stream_embed_notify_proc_stream_user_closed(handler);
}

void raidkon_unified_resource_stream_fclose_native_backing(zend_object *handler)
{
	raidkon_resource_stream_object *intern;
	zval args[1], ret;

	handler = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!handler) {
		return;
	}

	intern = raidkon_resource_stream_from_obj(handler);
	if (Z_TYPE(intern->rs) == IS_UNDEF || !raidkon_stream_is_php_stream_handle(&intern->rs)) {
		return;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	raidkon_stream_call_php("fclose", &ret, 1, args);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&args[0]);
	raidkon_stream_select_handler_pins_release_for(handler);
	ZVAL_UNDEF(&intern->rs);
	intern->closed = 1;
}

bool raidkon_unified_stream_handler_is_embed_os_proc_pipe_object(zend_object *handler)
{
	zend_class_entry *embed_proc_pipe_ce;
	zend_object *resolved;
	zval args[1], ret;

	if (!raidkon_stream_is_embed_host() || !handler) {
		return 0;
	}

	resolved = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!resolved || !raidkon_unified_resource_stream_ce
		|| !instanceof_function(resolved->ce, raidkon_unified_resource_stream_ce)) {
		return 0;
	}

	embed_proc_pipe_ce = raidkon_exec_lookup_class("zetep\\codeguard_binary\\stream\\EmbedProcPipeResource");
	if (!embed_proc_pipe_ce) {
		return 0;
	}

	ZVAL_OBJ_COPY(&args[0], resolved);
	if (raidkon_exec_call_static(embed_proc_pipe_ce, "isProcStream", args, 1, &ret) == SUCCESS) {
		bool yes = Z_TYPE(ret) == IS_TRUE;
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&args[0]);
		return yes;
	}
	zval_ptr_dtor(&args[0]);

	return 0;
}

typedef struct {
	zend_object *handler;
	bool user_fclosed;
	int bridge_endpoint_id;
} raidkon_embed_proc_unified_entry;

static HashTable raidkon_embed_proc_unified_registry;
static bool raidkon_embed_proc_unified_registry_inited;

static HashTable raidkon_embed_proc_relay_closed_fds;
static bool raidkon_embed_proc_relay_closed_fds_inited;

static bool raidkon_embed_proc_unified_entry_is_open(raidkon_embed_proc_unified_entry *entry);

static void raidkon_embed_proc_relay_closed_fds_init(void)
{
	if (raidkon_embed_proc_relay_closed_fds_inited) {
		return;
	}

	zend_hash_init(&raidkon_embed_proc_relay_closed_fds, 8, NULL, NULL, 0);
	raidkon_embed_proc_relay_closed_fds_inited = 1;
}

void raidkon_unified_embed_proc_pipe_mark_relay_closed(int proc_fd)
{
	if (proc_fd < 0) {
		return;
	}

	raidkon_embed_proc_relay_closed_fds_init();
	{
		zval zv;

		ZVAL_TRUE(&zv);
		zend_hash_index_update(&raidkon_embed_proc_relay_closed_fds, (zend_ulong) proc_fd, &zv);
	}
}

bool raidkon_unified_embed_proc_pipe_relay_closed(int proc_fd)
{
	if (proc_fd < 0) {
		return 0;
	}

	raidkon_embed_proc_relay_closed_fds_init();

	return zend_hash_index_exists(&raidkon_embed_proc_relay_closed_fds, (zend_ulong) proc_fd);
}

static void raidkon_embed_proc_relay_closed_fds_shutdown(void)
{
	if (!raidkon_embed_proc_relay_closed_fds_inited) {
		return;
	}

	zend_hash_destroy(&raidkon_embed_proc_relay_closed_fds);
	raidkon_embed_proc_relay_closed_fds_inited = 0;
}

static void raidkon_embed_proc_unified_entry_dtor(zval *zv)
{
	raidkon_embed_proc_unified_entry *entry = Z_PTR_P(zv);

	if (!entry) {
		return;
	}

	if (entry->handler) {
		OBJ_RELEASE(entry->handler);
	}
	efree(entry);
}

static void raidkon_embed_proc_unified_registry_init(void)
{
	if (raidkon_embed_proc_unified_registry_inited) {
		return;
	}

	zend_hash_init(&raidkon_embed_proc_unified_registry, 8, NULL, raidkon_embed_proc_unified_entry_dtor, 0);
	raidkon_embed_proc_unified_registry_inited = 1;
}

static void raidkon_embed_proc_unified_registry_shutdown(void)
{
	if (!raidkon_embed_proc_unified_registry_inited) {
		return;
	}

	zend_hash_destroy(&raidkon_embed_proc_unified_registry);
	raidkon_embed_proc_unified_registry_inited = 0;
}

void raidkon_unified_embed_proc_pipe_register_unified(zval *unified, zend_object *handler)
{
	raidkon_embed_proc_unified_entry *entry;
	zend_ulong handle;
	zval zv;
	zval *entry_zv;

	if (!unified || !handler || !raidkon_unified_stream_zval_is_resource(unified)) {
		return;
	}

	raidkon_embed_proc_unified_registry_init();
	handle = (zend_ulong) Z_RES_HANDLE_P(unified);
	entry_zv = zend_hash_index_find(&raidkon_embed_proc_unified_registry, handle);
	if (entry_zv) {
		/* Хендлы ресурсов переиспользуются, а запись живёт до конца запроса.
		 * По совпадению хендла нельзя считать поток зарегистрированным: иначе
		 * новый пайп не попадёт в реестр, а set_bridge_endpoint выставит
		 * endpoint уже закрытому хендлеру — poll для нового пайпа не
		 * зарегистрируется, и stream_select его не увидит. */
		if (raidkon_embed_proc_unified_entry_is_open(Z_PTR_P(entry_zv))) {
			return;
		}
		zend_hash_index_del(&raidkon_embed_proc_unified_registry, handle);
	}

	entry = ecalloc(1, sizeof(*entry));
	entry->handler = handler;
	entry->user_fclosed = 0;
	entry->bridge_endpoint_id = 0;
	GC_ADDREF(handler);
	ZVAL_PTR(&zv, entry);
	zend_hash_index_update(&raidkon_embed_proc_unified_registry, handle, &zv);
}

void raidkon_unified_embed_proc_pipe_set_bridge_endpoint(zend_object *handler, int endpoint_id)
{
	zend_ulong handle;
	zval *entry_zv;
	raidkon_embed_proc_unified_entry *entry;
	zval unified;

	if (!handler || endpoint_id <= 0 || !raidkon_embed_proc_unified_registry_inited) {
		return;
	}

	if (!raidkon_unified_resource_stream_return_cached_unified(handler, &unified)) {
		return;
	}

	handle = (zend_ulong) Z_RES_HANDLE_P(&unified);
	entry_zv = zend_hash_index_find(&raidkon_embed_proc_unified_registry, handle);
	if (entry_zv) {
		php_stream *stream;

		entry = Z_PTR_P(entry_zv);
		entry->bridge_endpoint_id = endpoint_id;
		stream = raidkon_stream_from_zval(&unified);
		if (stream) {
			raidkon_unified_stream_register_endpoint_poll(endpoint_id, stream);
		}
	}
	zval_ptr_dtor(&unified);
}

void raidkon_unified_embed_proc_pipe_signal_poll_for_endpoint(int endpoint_id)
{
	zend_ulong handle;
	zval *entry_zv;
	raidkon_embed_proc_unified_entry *entry;
	zval unified;
	php_stream *stream;

	if (endpoint_id <= 0 || !raidkon_embed_proc_unified_registry_inited) {
		return;
	}

	ZEND_HASH_FOREACH_NUM_KEY_VAL(&raidkon_embed_proc_unified_registry, handle, entry_zv) {
		(void) handle;
		entry = Z_PTR_P(entry_zv);
		if (!entry || !entry->handler || entry->bridge_endpoint_id != endpoint_id) {
			continue;
		}
		if (!raidkon_unified_resource_stream_return_cached_unified(entry->handler, &unified)) {
			continue;
		}
		stream = raidkon_stream_from_zval(&unified);
		if (stream) {
			raidkon_unified_stream_signal_poll_pipe(stream);
		}
		zval_ptr_dtor(&unified);
	} ZEND_HASH_FOREACH_END();
}

bool raidkon_unified_embed_proc_pipe_fclose_user_zval(zval *unified)
{
	php_stream *stream;
	zend_object *handler_obj = NULL;
	raidkon_embed_proc_unified_entry *entry = NULL;
	zend_ulong handle = 0;
	zval *entry_zv;
	zend_object *resolved;

	if (!raidkon_stream_is_embed_host() || !unified || Z_TYPE_P(unified) != IS_RESOURCE) {
		return 0;
	}

	raidkon_embed_proc_unified_registry_init();
	handle = (zend_ulong) Z_RES_HANDLE_P(unified);
	entry_zv = zend_hash_index_find(&raidkon_embed_proc_unified_registry, handle);
	if (entry_zv) {
		entry = Z_PTR_P(entry_zv);
		if (entry->user_fclosed) {
			return 1;
		}
	}

	stream = raidkon_stream_from_zval(unified);
	if (stream && raidkon_unified_stream_is_embed_os_proc_pipe_stream(stream) && php_stream_eof(stream)) {
		return 1;
	}

	if (stream && raidkon_unified_stream_is_embed_os_proc_pipe_stream(stream)) {
		handler_obj = raidkon_unified_stream_handler_object(stream);
	} else if (entry) {
		handler_obj = entry->handler;
	} else if (stream) {
		return 0;
	} else {
		/* Prior user fclose tore down handler; swallow finally-block re-fclose. */
		return 1;
	}

	resolved = handler_obj ? raidkon_unified_resource_stream_resolve_handler(handler_obj) : NULL;
	if (entry && entry->user_fclosed) {
		return 1;
	}
	if (resolved) {
		raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(resolved);
		if (intern->user_proc_closed) {
			return 1;
		}
	}

	if (resolved) {
		raidkon_unified_resource_stream_mark_embed_proc_user_closed_embed_fclose(resolved);
	}

	if (stream && handler_obj) {
		raidkon_unified_stream_forget_cached_unified(handler_obj, stream);
	}

	if (entry) {
		entry->user_fclosed = 1;
	}

	return 1;
}

/* Жив ли пайп, записанный в реестр.
 *
 * Реестр нужен для пина хендлеров на время stream_select, поэтому записи в нём
 * живут до конца запроса. Признак user_fclosed выставляется только в
 * raidkon_unified_embed_proc_pipe_fclose_user_zval, то есть когда поток закрыли
 * явным fclose(). Обычный путь proc_close (PHPUnit, popen) закрывает пайпы
 * иначе, и флаг остаётся нулевым.
 *
 * Из-за этого счётчик реестра рос на единицу за каждый proc_close и никогда не
 * убывал: замер дал phpOpen=1 при cRegistryOpen=41. EmbedExecuteProcess берёт
 * max() от своего подсчёта и этого счётчика, поэтому «открытые пайпы» не
 * кончались никогда, и каждый proc_close уходил в deferOrphanProcCloseEpoch
 * вместо синхронного закрытия. Считаем по фактическому состоянию потока. */
static bool raidkon_embed_proc_unified_entry_is_open(raidkon_embed_proc_unified_entry *entry)
{
	zend_object *resolved;
	raidkon_resource_stream_object *intern;

	if (!entry || entry->user_fclosed || !entry->handler) {
		return 0;
	}

	resolved = raidkon_unified_resource_stream_resolve_handler(entry->handler);
	if (!resolved) {
		return 0;
	}

	intern = raidkon_resource_stream_from_obj(resolved);

	return !(raidkon_resource_stream_is_closed(intern) || intern->user_proc_closed);
}

int raidkon_unified_embed_proc_count_open_registry(void)
{
	zend_ulong handle;
	zval *entry_zv;
	int open = 0;
	zend_ulong *dead = NULL;
	uint32_t dead_count = 0, dead_cap = 0;

	if (!raidkon_stream_is_embed_host() || !raidkon_embed_proc_unified_registry_inited) {
		return 0;
	}

	/* Запись реестра держит GC_ADDREF на хендлер, поэтому сам хендлер не умирает
	 * никогда, и проверка по его внутреннему состоянию бесполезна: закрытый
	 * поток продолжает выглядеть открытым. Замер на ramsey-uuid: phpOpen=1 при
	 * cRegistryOpen=41, +1 за каждый proc_close.
	 *
	 * Точный признак смерти — владение: если на объект ссылается только реестр,
	 * то есть refcount равен его собственному GC_ADDREF, поток уже никем не
	 * используется. Такие записи удаляются, а их GC_ADDREF освобождается dtor'ом
	 * записи — иначе закрытые пайпы копились до конца запроса. */
	ZEND_HASH_FOREACH_NUM_KEY_VAL(&raidkon_embed_proc_unified_registry, handle, entry_zv) {
		raidkon_embed_proc_unified_entry *entry = Z_PTR_P(entry_zv);

		if (!entry || entry->user_fclosed || !entry->handler) {
			continue;
		}
		if (GC_REFCOUNT(entry->handler) > 1) {
			open++;
			continue;
		}
		if (dead_count == dead_cap) {
			dead_cap = dead_cap ? dead_cap * 2 : 16;
			dead = dead ? erealloc(dead, dead_cap * sizeof(*dead)) : emalloc(dead_cap * sizeof(*dead));
		}
		dead[dead_count++] = handle;
	} ZEND_HASH_FOREACH_END();

	for (uint32_t i = 0; i < dead_count; i++) {
		zend_hash_index_del(&raidkon_embed_proc_unified_registry, dead[i]);
	}
	if (dead) {
		efree(dead);
	}

	return open;
}

static PHP_METHOD(ResourceStream, exportProcOpenHandle)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	if (raidkon_resource_stream_is_closed(intern) || Z_TYPE(intern->rs) == IS_UNDEF) {
		RETURN_NULL();
	}

	RETURN_COPY(&intern->rs);
}

static PHP_METHOD(ResourceStream, isClosed)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(raidkon_resource_stream_is_closed(intern) || intern->user_proc_closed);
}

static PHP_METHOD(ResourceStream, shouldCloseHandlerWhenResourceCloses)
{
	/* Native proc pipe fd must outlive any single unified wrapper (stream_select prune). */
	RETURN_FALSE;
}

static bool raidkon_unified_owner_supports_unified_cache(zend_object *owner)
{
	if (!owner) {
		return 0;
	}

	if (raidkon_unified_owner_is_resource_stream(owner)) {
		return 1;
	}

	return zend_hash_str_exists(
		&owner->ce->function_table,
		"peekUnifiedResource",
		sizeof("peekUnifiedResource") - 1
	);
}

bool raidkon_unified_stream_skip_unified_cache(zend_object *handler)
{
	zend_object *owner;

	if (!handler) {
		return 0;
	}

	owner = raidkon_unified_stream_cache_owner(handler);
	if (!owner) {
		return 0;
	}

	/* Embed proc pipe handlers (EmbedPhpRuntimeStd*): never cache unified resource on
	 * the handler object — php_stream already holds a handler ref (proxy or embed). */
	return zend_hash_str_exists(
		&owner->ce->function_table,
		"peekUnifiedResource",
		sizeof("peekUnifiedResource") - 1
	);
}

void raidkon_unified_stream_prepare_embed_pipe_resource(zend_object *handler)
{
	zend_object *owner;
	zval ret, arg1, arg2;

	if (!raidkon_unified_stream_skip_unified_cache(handler)) {
		return;
	}

	owner = raidkon_unified_stream_cache_owner(handler);
	if (!owner) {
		return;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		owner,
		owner->ce,
		NULL,
		"releaseUnifiedResource",
		sizeof("releaseUnifiedResource") - 1,
		&ret,
		0,
		&arg1,
		&arg2
	);
	zval_ptr_dtor(&ret);
}

bool raidkon_unified_resource_stream_return_cached_unified(zend_object *handler, zval *return_value)
{
	zend_object *owner;
	raidkon_resource_stream_object *intern;

	if (raidkon_unified_stream_skip_unified_cache(handler)) {
		return 0;
	}

	/* ProxyNativeStream wrappers own their unified resource independently. */
	if (raidkon_unified_proxy_native_stream_ce
		&& instanceof_function(handler->ce, raidkon_unified_proxy_native_stream_ce)) {
		return 0;
	}

	owner = raidkon_unified_stream_cache_owner(handler);
	if (!owner || !raidkon_unified_owner_supports_unified_cache(owner)) {
		return 0;
	}

	if (raidkon_unified_owner_is_resource_stream(owner)) {
		intern = raidkon_resource_stream_from_obj(owner);
		if (!raidkon_unified_stream_zval_is_resource(&intern->unified_resource)) {
			return 0;
		}

		if (!raidkon_unified_cached_unified_alive(&intern->unified_resource)) {
			zval_ptr_dtor(&intern->unified_resource);
			ZVAL_UNDEF(&intern->unified_resource);
			return 0;
		}

		ZVAL_COPY(return_value, &intern->unified_resource);

		return 1;
	}

	return raidkon_unified_owner_peek_unified(owner, return_value);
}

void raidkon_unified_resource_stream_cache_unified(zend_object *handler, zval *unified)
{
	zend_object *owner;
	raidkon_resource_stream_object *intern;

	if (!handler || !unified || !raidkon_unified_stream_zval_is_resource(unified)) {
		return;
	}

	if (raidkon_unified_stream_skip_unified_cache(handler)) {
		return;
	}

	/* Do not pin on inner ResourceStream — breaks proxy inject memory streams on fclose. */
	if (raidkon_unified_proxy_native_stream_ce
		&& instanceof_function(handler->ce, raidkon_unified_proxy_native_stream_ce)) {
		return;
	}

	owner = raidkon_unified_stream_cache_owner(handler);
	if (!owner || !raidkon_unified_owner_supports_unified_cache(owner)) {
		return;
	}

	if (raidkon_unified_owner_is_resource_stream(owner)) {
		intern = raidkon_resource_stream_from_obj(owner);
		if (Z_TYPE(intern->unified_resource) != IS_UNDEF) {
			return;
		}

		ZVAL_COPY(&intern->unified_resource, unified);
		return;
	}

	raidkon_unified_owner_remember_unified(owner, unified);
}

static bool raidkon_stream_zval_same_php_stream(zval *zv, php_stream *stream)
{
	php_stream *candidate;

	if (!zv || !stream || Z_TYPE_P(zv) == IS_UNDEF) {
		return 0;
	}

	candidate = raidkon_stream_zval_php_stream(zv);

	return candidate != NULL && candidate == stream;
}

void raidkon_unified_stream_forget_cached_unified(zend_object *handler, php_stream *closing_stream)
{
	zend_object *owner;
	raidkon_resource_stream_object *intern;
	zval ret, arg1, arg2;

	owner = raidkon_unified_stream_cache_owner(handler);
	if (!owner || !raidkon_unified_owner_supports_unified_cache(owner)) {
		return;
	}

	if (raidkon_unified_owner_is_resource_stream(owner)) {
		intern = raidkon_resource_stream_from_obj(owner);
		if (Z_TYPE(intern->unified_resource) != IS_UNDEF) {
			if (closing_stream
				&& raidkon_stream_zval_same_php_stream(&intern->unified_resource, closing_stream)) {
				ZVAL_UNDEF(&intern->unified_resource);
			} else {
				zval_ptr_dtor(&intern->unified_resource);
				ZVAL_UNDEF(&intern->unified_resource);
			}
		}
		return;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		owner,
		owner->ce,
		NULL,
		"releaseUnifiedResource",
		sizeof("releaseUnifiedResource") - 1,
		&ret,
		0,
		&arg1,
		&arg2
	);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ResourceStream, getWrapperType)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	if (!raidkon_resource_stream_meta_fetch(intern, &meta)) {
		RETURN_NULL();
	}

	zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "wrapper_type", sizeof("wrapper_type") - 1);
	if (zv && Z_TYPE_P(zv) == IS_STRING) {
		RETVAL_COPY(zv);
	} else {
		RETVAL_NULL();
	}
	zval_ptr_dtor(&meta);
}

static PHP_METHOD(ResourceStream, getWrapperData)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	if (!raidkon_resource_stream_meta_fetch(intern, &meta)) {
		RETURN_NULL();
	}

	zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "wrapper_data", sizeof("wrapper_data") - 1);
	if (zv) {
		RETVAL_COPY(zv);
	} else {
		RETVAL_NULL();
	}
	zval_ptr_dtor(&meta);
}

static PHP_METHOD(ResourceStream, getUri)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	if (!raidkon_resource_stream_meta_fetch(intern, &meta)) {
		RETURN_NULL();
	}

	zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "uri", sizeof("uri") - 1);
	if (zv && (Z_TYPE_P(zv) == IS_STRING || Z_TYPE_P(zv) == IS_NULL)) {
		RETVAL_COPY(zv);
	} else {
		RETVAL_NULL();
	}
	zval_ptr_dtor(&meta);
}

static PHP_METHOD(ResourceStream, getMediaType)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	if (!raidkon_resource_stream_meta_fetch(intern, &meta)) {
		RETURN_NULL();
	}

	zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "mediatype", sizeof("mediatype") - 1);
	if (zv && (Z_TYPE_P(zv) == IS_STRING || Z_TYPE_P(zv) == IS_NULL)) {
		RETVAL_COPY(zv);
	} else {
		RETVAL_NULL();
	}
	zval_ptr_dtor(&meta);
}

static PHP_METHOD(ResourceStream, read)
{
	zend_long length;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_EMPTY_STRING();
	}

	ZVAL_COPY(&args[0], &intern->rs);
	ZVAL_LONG(&args[1], length);
	if (raidkon_stream_call_php("fread", &ret, 2, args) == SUCCESS && Z_TYPE(ret) == IS_STRING) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_EMPTY_STRING();
	}
}

static PHP_METHOD(ResourceStream, write)
{
	zend_string *data;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_LONG(0);
	}

	ZVAL_COPY(&args[0], &intern->rs);
	ZVAL_STR_COPY(&args[1], data);
	if (raidkon_stream_call_php("fwrite", &ret, 2, args) == SUCCESS && Z_TYPE(ret) == IS_LONG) {
		zend_long written = Z_LVAL(ret);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&args[0]);
		zval_ptr_dtor(&args[1]);
		if (written > 0
			&& raidkon_unified_stream_handler_is_embed_os_proc_pipe_object(Z_OBJ_P(getThis()))) {
			raidkon_unified_stream_embed_pump_stdin_relays();
		}
		RETURN_LONG(written);
	}
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&args[1]);
	RETURN_LONG(0);
}

static PHP_METHOD(ResourceStream, eof)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_TRUE;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("feof", &ret, 1, args) == SUCCESS) {
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
	}

	RETURN_TRUE;
}

static PHP_METHOD(ResourceStream, flush)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], ret;

	if (!raidkon_resource_stream_is_closed(intern) && raidkon_stream_is_php_stream_handle(&intern->rs)) {
		ZVAL_COPY(&args[0], &intern->rs);
		raidkon_stream_call_php("fflush", &ret, 1, args);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&args[0]);
	}
}

static PHP_METHOD(ResourceStream, seek)
{
	zend_long offset, whence;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[3], ret;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(whence)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_LONG(-1);
	}

	ZVAL_COPY(&args[0], &intern->rs);
	ZVAL_LONG(&args[1], offset);
	ZVAL_LONG(&args[2], whence);
	if (raidkon_stream_call_php("fseek", &ret, 3, args) == SUCCESS && Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETURN_LONG(-1);
	}
}

static PHP_METHOD(ResourceStream, tell)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_LONG(0);
	}

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("ftell", &ret, 1, args) == SUCCESS && Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETURN_LONG(0);
	}
}

static PHP_METHOD(ResourceStream, getStat)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], stat_ret, statinfo_ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("fstat", &stat_ret, 1, args) != SUCCESS
		|| Z_TYPE(stat_ret) != IS_ARRAY) {
		zval_ptr_dtor(&stat_ret);
		RETURN_NULL();
	}

	if (raidkon_stream_call_user(
		"raidkon\\unified\\polyfill\\fs\\statInfoFromArray",
		&statinfo_ret,
		1,
		&stat_ret
	) == SUCCESS && Z_TYPE(statinfo_ret) == IS_OBJECT) {
		RETVAL_COPY_VALUE(&statinfo_ret);
	} else {
		RETURN_NULL();
	}
	zval_ptr_dtor(&stat_ret);
}

static PHP_METHOD(ResourceStream, isReadable)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zend_string *mode = raidkon_resource_stream_mode(intern);
	bool result = raidkon_resource_stream_mode_allows_read(ZSTR_VAL(mode));

	zend_string_release(mode);
	RETURN_BOOL(result);
}

static PHP_METHOD(ResourceStream, isWritable)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zend_string *mode = raidkon_resource_stream_mode(intern);
	bool result = raidkon_resource_stream_mode_allows_write(ZSTR_VAL(mode));

	zend_string_release(mode);
	RETURN_BOOL(result);
}

static PHP_METHOD(ResourceStream, isSeekable)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;
	bool seekable = 0;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	if (raidkon_resource_stream_meta_fetch(intern, &meta)) {
		zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "seekable", sizeof("seekable") - 1);
		seekable = zv && Z_TYPE_P(zv) == IS_TRUE;
		zval_ptr_dtor(&meta);
	}

	RETURN_BOOL(seekable);
}

static PHP_METHOD(ResourceStream, isBinary)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zend_string *mode = raidkon_resource_stream_mode(intern);
	bool result = strstr(ZSTR_VAL(mode), "b") != NULL;

	zend_string_release(mode);
	RETURN_BOOL(result);
}

static PHP_METHOD(ResourceStream, getMode)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_STR(raidkon_resource_stream_mode(intern));
}

static PHP_METHOD(ResourceStream, isTimedOut)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;
	bool timed_out = 0;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	if (raidkon_resource_stream_meta_fetch(intern, &meta)) {
		zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "timed_out", sizeof("timed_out") - 1);
		timed_out = zv && Z_TYPE_P(zv) == IS_TRUE;
		zval_ptr_dtor(&meta);
	}

	RETURN_BOOL(timed_out);
}

static PHP_METHOD(ResourceStream, isBlocking)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;
	bool blocked = 1;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_TRUE;
	}

	if (raidkon_resource_stream_meta_fetch(intern, &meta)) {
		zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "blocked", sizeof("blocked") - 1);
		blocked = !zv || Z_TYPE_P(zv) == IS_TRUE;
		zval_ptr_dtor(&meta);
	}

	RETURN_BOOL(blocked);
}

static PHP_METHOD(ResourceStream, getUnreadBytes)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval meta;
	zend_long unread = 0;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_LONG(0);
	}

	if (raidkon_resource_stream_meta_fetch(intern, &meta)) {
		zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "unread_bytes", sizeof("unread_bytes") - 1);
		if (zv) {
			unread = zval_get_long(zv);
		}
		zval_ptr_dtor(&meta);
	}

	RETURN_LONG(unread);
}

static PHP_METHOD(ResourceStream, isReadableForSelect)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zend_string *mode;
	zend_long unread = 0;
	zval meta;
	php_stream *stream = NULL;
	int select_fd = -1;
	struct pollfd pfd;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	mode = raidkon_resource_stream_mode(intern);
	if (!raidkon_resource_stream_mode_allows_read(ZSTR_VAL(mode))) {
		zend_string_release(mode);
		RETURN_FALSE;
	}
	zend_string_release(mode);

	if (raidkon_resource_stream_meta_fetch(intern, &meta)) {
		zval *zv = zend_hash_str_find(Z_ARRVAL(meta), "unread_bytes", sizeof("unread_bytes") - 1);
		if (zv) {
			unread = zval_get_long(zv);
		}
		zval_ptr_dtor(&meta);
	}
	if (unread > 0) {
		RETURN_TRUE;
	}

	php_stream_from_zval_no_verify(stream, &intern->rs);
	if (stream) {
		if (raidkon_unified_stream_has_raidkon_data(stream)) {
			select_fd = raidkon_unified_stream_select_poll_fd_nosync(stream, false);
		} else {
			php_socket_t os_fd;

			if (php_stream_cast(stream, PHP_STREAM_AS_FD_FOR_SELECT | PHP_STREAM_CAST_INTERNAL, (void *) &os_fd, 0) == SUCCESS) {
				select_fd = (int) os_fd;
			}
		}
	}

	if (select_fd >= 0) {
		pfd.fd = select_fd;
		pfd.events = POLLIN | POLLPRI;
		pfd.revents = 0;
		if (poll(&pfd, 1, 0) > 0 && (pfd.revents & (POLLIN | POLLPRI))) {
			RETURN_TRUE;
		}
	}

	{
		zval args[1], eof_ret;

		ZVAL_COPY(&args[0], &intern->rs);
		if (raidkon_stream_call_php("feof", &eof_ret, 1, args) == SUCCESS && Z_TYPE(eof_ret) == IS_TRUE) {
			RETURN_FALSE;
		}
		zval_ptr_dtor(&eof_ret);
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, isWritableForSelect)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zend_string *mode;
	bool result;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	mode = raidkon_resource_stream_mode(intern);
	result = raidkon_resource_stream_mode_allows_write(ZSTR_VAL(mode));
	zend_string_release(mode);
	RETURN_BOOL(result);
}

static PHP_METHOD(ResourceStream, isExceptForSelect)
{
	zend_function *readable_fn;

	readable_fn = zend_hash_str_find_ptr(
		&Z_OBJCE_P(ZEND_THIS)->function_table,
		"isReadableForSelect",
		sizeof("isReadableForSelect") - 1
	);
	if (readable_fn) {
		zend_call_known_function(readable_fn, Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), return_value, 0, NULL, NULL);
		return;
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, setBlocking)
{
	bool blocking;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_BOOL(blocking)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_resource_stream_is_closed(intern)) {
		ZVAL_COPY(&args[0], &intern->rs);
		ZVAL_BOOL(&args[1], blocking);
		raidkon_stream_call_php("stream_set_blocking", &ret, 2, args);
		zval_ptr_dtor(&ret);
	}
}

static PHP_METHOD(ResourceStream, setReadTimeout)
{
	zend_long seconds, microseconds = 0;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[3], ret;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(seconds)
		Z_PARAM_LONG(microseconds)
	ZEND_PARSE_PARAMETERS_END();

	intern->read_timeout_seconds = seconds;
	intern->read_timeout_microseconds = microseconds;

	if (!raidkon_resource_stream_is_closed(intern)) {
		ZVAL_COPY(&args[0], &intern->rs);
		ZVAL_LONG(&args[1], seconds);
		ZVAL_LONG(&args[2], microseconds);
		raidkon_stream_call_php("stream_set_timeout", &ret, 3, args);
		zval_ptr_dtor(&ret);
	}
}

static PHP_METHOD(ResourceStream, setChunkSize)
{
	zend_long size;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	intern->chunk_size = size;
	if (!raidkon_resource_stream_is_closed(intern)) {
		ZVAL_COPY(&args[0], &intern->rs);
		ZVAL_LONG(&args[1], size);
		raidkon_stream_call_php("stream_set_chunk_size", &ret, 2, args);
		zval_ptr_dtor(&ret);
	}
}

static PHP_METHOD(ResourceStream, setReadBuffer)
{
	zend_long size;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	intern->read_buffer = size;
	if (!raidkon_resource_stream_is_closed(intern)) {
		ZVAL_COPY(&args[0], &intern->rs);
		ZVAL_LONG(&args[1], size);
		raidkon_stream_call_php("stream_set_read_buffer", &ret, 2, args);
		zval_ptr_dtor(&ret);
	}
}

static PHP_METHOD(ResourceStream, setWriteBuffer)
{
	zend_long size;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	intern->write_buffer = size;
	if (!raidkon_resource_stream_is_closed(intern)) {
		ZVAL_COPY(&args[0], &intern->rs);
		ZVAL_LONG(&args[1], size);
		raidkon_stream_call_php("stream_set_write_buffer", &ret, 2, args);
		zval_ptr_dtor(&ret);
	}
}

static PHP_METHOD(ResourceStream, getReadTimeoutSeconds)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(intern->read_timeout_seconds);
}

static PHP_METHOD(ResourceStream, getReadTimeoutMicroseconds)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(intern->read_timeout_microseconds);
}

static PHP_METHOD(ResourceStream, getChunkSize)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(intern->chunk_size);
}

static PHP_METHOD(ResourceStream, getReadBuffer)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(intern->read_buffer);
}

static PHP_METHOD(ResourceStream, getWriteBuffer)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(intern->write_buffer);
}

static PHP_METHOD(ResourceStream, supportsLock)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("stream_supports_lock", &ret, 1, args) == SUCCESS) {
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, lock)
{
	zval *operation;
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;
	int flags;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(operation)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	flags = raidkon_stream_flock_flags(operation);
	if (!flags) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	ZVAL_LONG(&args[1], flags);
	if (raidkon_stream_call_php("flock", &ret, 2, args) == SUCCESS) {
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, unlock)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	ZVAL_LONG(&args[1], LOCK_UN);
	if (raidkon_stream_call_php("flock", &ret, 2, args) == SUCCESS) {
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, isTty)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("stream_isatty", &ret, 1, args) == SUCCESS) {
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, isLocal)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[1], ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("stream_is_local", &ret, 1, args) == SUCCESS) {
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
	}

	RETURN_FALSE;
}

static PHP_METHOD(ResourceStream, getNativeResource)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));
	zval create_args[1], create_ret;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	if (Z_TYPE(intern->unified_resource) == IS_RESOURCE
		|| raidkon_stream_is_php_stream_handle(&intern->unified_resource)) {
		RETURN_ZVAL(&intern->unified_resource, 1, 0);
	}

	ZVAL_OBJ(&create_args[0], Z_OBJ_P(getThis()));
	if (raidkon_stream_call_user(
		"raidkon\\unified\\polyfill\\stream\\createResource",
		&create_ret,
		1,
		create_args
	) == SUCCESS && Z_TYPE(create_ret) == IS_RESOURCE) {
		ZVAL_COPY(&intern->unified_resource, &create_ret);
		RETVAL_COPY_VALUE(&create_ret);
	} else {
		RETURN_NULL();
	}
}

static PHP_METHOD(ResourceStream, release)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	if (intern->closed) {
		return;
	}

	/* Detach from ProcessPipes without fclose — userland pipe resources may still be open. */
	if (Z_TYPE(intern->unified_resource) != IS_UNDEF) {
		zval_ptr_dtor(&intern->unified_resource);
		ZVAL_UNDEF(&intern->unified_resource);
	}
}

/* --- StreamWrapper --- */

typedef struct {
	zval context;
	zval handler;
	zend_object std;
} raidkon_stream_wrapper_object;

static zend_object_handlers raidkon_stream_wrapper_handlers;

static inline raidkon_stream_wrapper_object *raidkon_stream_wrapper_from_obj(zend_object *obj)
{
	return (raidkon_stream_wrapper_object *)((char *)obj - XtOffsetOf(raidkon_stream_wrapper_object, std));
}

static void raidkon_stream_wrapper_free_obj(zend_object *object)
{
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(object);

	zval_ptr_dtor(&intern->context);
	zval_ptr_dtor(&intern->handler);
	zend_object_std_dtor(object);
}

static zend_object *raidkon_stream_wrapper_create_obj(zend_class_entry *ce)
{
	raidkon_stream_wrapper_object *intern = zend_object_alloc(sizeof(raidkon_stream_wrapper_object), ce);

	zend_object_std_init(&intern->std, ce);
	object_properties_init(&intern->std, ce);
	intern->std.handlers = &raidkon_stream_wrapper_handlers;
	ZVAL_UNDEF(&intern->context);
	ZVAL_UNDEF(&intern->handler);

	return &intern->std;
}

static zval *raidkon_stream_wrapper_handler(raidkon_stream_wrapper_object *intern)
{
	if (Z_TYPE(intern->handler) == IS_OBJECT) {
		return &intern->handler;
	}

	return NULL;
}

static PHP_METHOD(StreamWrapper, stream_open)
{
	zend_string *path, *mode;
	zend_long options;
	zend_string *opened_path = NULL;
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval opts_args[1], opts_ret, *handler;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_STR(path)
		Z_PARAM_STR(mode)
		Z_PARAM_LONG(options)
		Z_PARAM_STR_OR_NULL(opened_path)
	ZEND_PARSE_PARAMETERS_END();

	(void) path;
	(void) mode;
	(void) options;
	(void) opened_path;

	ZVAL_COPY(&opts_args[0], &intern->context);
	if (raidkon_stream_call_php("stream_context_get_options", &opts_ret, 1, opts_args) != SUCCESS
		|| Z_TYPE(opts_ret) != IS_ARRAY) {
		RETURN_FALSE;
	}

	handler = zend_hash_str_find(Z_ARRVAL(opts_ret), "raidkonunified", sizeof("raidkonunified") - 1);
	if (!handler || Z_TYPE_P(handler) != IS_ARRAY) {
		zval_ptr_dtor(&opts_ret);
		RETURN_FALSE;
	}

	zval *handler_zv = zend_hash_str_find(Z_ARRVAL_P(handler), "handler", sizeof("handler") - 1);
	if (!handler_zv || Z_TYPE_P(handler_zv) != IS_OBJECT
		|| !instanceof_function(Z_OBJCE_P(handler_zv), raidkon_unified_stream_interface_ce)) {
		zval_ptr_dtor(&opts_ret);
		RETURN_FALSE;
	}

	ZVAL_COPY(&intern->handler, handler_zv);
	zval_ptr_dtor(&opts_ret);
	RETURN_TRUE;
}

static PHP_METHOD(StreamWrapper, stream_read)
{
	zend_long count;
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(count)
	ZEND_PARSE_PARAMETERS_END();

	if (!handler) {
		RETURN_EMPTY_STRING();
	}

	ZVAL_LONG(&arg1, count);
	ZVAL_UNDEF(&arg2);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "read", sizeof("read") - 1, &ret, 1, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_STRING) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		RETURN_EMPTY_STRING();
	}
}

static PHP_METHOD(StreamWrapper, stream_write)
{
	zend_string *data;
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	if (!handler) {
		RETURN_LONG(0);
	}

	ZVAL_STR_COPY(&arg1, data);
	ZVAL_UNDEF(&arg2);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "write", sizeof("write") - 1, &ret, 1, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETURN_LONG(0);
	}
}

static PHP_METHOD(StreamWrapper, stream_close)
{
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	if (!handler) {
		return;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "close", sizeof("close") - 1, &ret, 0, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(StreamWrapper, stream_eof)
{
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	if (!handler) {
		RETURN_TRUE;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "eof", sizeof("eof") - 1, &ret, 0, &arg1, &arg2);
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

static PHP_METHOD(StreamWrapper, stream_flush)
{
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	if (!handler) {
		RETURN_TRUE;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "flush", sizeof("flush") - 1, &ret, 0, &arg1, &arg2);
	zval_ptr_dtor(&ret);
	RETURN_TRUE;
}

static PHP_METHOD(StreamWrapper, stream_seek)
{
	zend_long offset, whence;
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(whence)
	ZEND_PARSE_PARAMETERS_END();

	if (!handler) {
		RETURN_FALSE;
	}

	ZVAL_LONG(&arg1, offset);
	ZVAL_LONG(&arg2, whence);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "seek", sizeof("seek") - 1, &ret, 2, &arg1, &arg2);
	RETURN_BOOL(Z_TYPE(ret) == IS_LONG && Z_LVAL(ret) >= 0);
}

static PHP_METHOD(StreamWrapper, stream_tell)
{
	raidkon_stream_wrapper_object *intern = raidkon_stream_wrapper_from_obj(Z_OBJ_P(getThis()));
	zval *handler = raidkon_stream_wrapper_handler(intern);
	zval ret, arg1, arg2;

	if (!handler) {
		RETURN_LONG(0);
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(Z_OBJ_P(handler), Z_OBJCE_P(handler), NULL, "tell", sizeof("tell") - 1, &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETURN_LONG(0);
	}
}

static PHP_METHOD(StreamWrapper, stream_stat)
{
	array_init(return_value);
}

/* --- Native --- */

static PHP_METHOD(Native, call)
{
	zend_string *internal;
	zval *args_array;
	zval stack_args[32];
	uint32_t argc = 0;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(internal)
		Z_PARAM_ARRAY(args_array)
	ZEND_PARSE_PARAMETERS_END();

	argc = (uint32_t) zend_hash_num_elements(Z_ARRVAL_P(args_array));
	if (argc > 32) {
		RETURN_FALSE;
	}

	{
		zval *item;
		uint32_t i = 0;

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(args_array), item) {
			ZVAL_COPY(&stack_args[i], item);
			i++;
		} ZEND_HASH_FOREACH_END();
	}

	if (raidkon_unified_stream_native_call(
		ZSTR_VAL(internal),
		stack_args,
		argc,
		return_value
	) == FAILURE) {
		for (uint32_t i = 0; i < argc; i++) {
			zval_ptr_dtor(&stack_args[i]);
		}
		RETURN_FALSE;
	}

	for (uint32_t i = 0; i < argc; i++) {
		zval_ptr_dtor(&stack_args[i]);
	}
}

/* --- polyfill functions --- */

static bool raidkon_stream_select_interrupted(zval *before, zval *after)
{
	if (!after || after == before || Z_TYPE_P(after) != IS_ARRAY) {
		return 0;
	}

	zval *msg = zend_hash_str_find(Z_ARRVAL_P(after), "message", sizeof("message") - 1);
	if (!msg || Z_TYPE_P(msg) != IS_STRING) {
		return 0;
	}

	return strstr(Z_STRVAL_P(msg), "Interrupted system call") != NULL;
}

static bool raidkon_stream_has_watch_streams(zval *read, zval *write, zval *except)
{
	return (read && Z_TYPE_P(read) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(read)) > 0)
		|| (write && Z_TYPE_P(write) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(write)) > 0)
		|| (except && Z_TYPE_P(except) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(except)) > 0);
}

static bool raidkon_stream_select_arrays_unchanged(zval *before, zval *after)
{
	if (!before) {
		return !after || Z_TYPE_P(after) == IS_NULL;
	}
	if (!after || Z_TYPE_P(after) == IS_NULL) {
		return 0;
	}
	if (Z_TYPE_P(before) != IS_ARRAY || Z_TYPE_P(after) != IS_ARRAY) {
		return 0;
	}

	{
		zval a, b;
		int cmp;

		ZVAL_COPY(&a, before);
		ZVAL_COPY(&b, after);
		cmp = zend_compare(&a, &b);
		zval_ptr_dtor(&a);
		zval_ptr_dtor(&b);

		return cmp == 0;
	}
}

static bool raidkon_stream_select_value_error_empty_arrays(void)
{
	zval *message;

	if (!EG(exception) || !zend_ce_value_error
		|| !instanceof_function(EG(exception)->ce, zend_ce_value_error)) {
		return 0;
	}

	message = zend_read_property(
		zend_ce_value_error,
		EG(exception),
		"message",
		sizeof("message") - 1,
		1,
		NULL
	);
	if (!message || Z_TYPE_P(message) != IS_STRING) {
		return 0;
	}

	return strstr(Z_STRVAL_P(message), "No stream arrays were passed") != NULL;
}

static php_stream *raidkon_stream_from_zval(zval *zv)
{
	php_stream *stream = NULL;

	if (Z_TYPE_P(zv) == IS_RESOURCE) {
		php_stream_from_zval_no_verify(stream, zv);

		return stream;
	}

	if (Z_TYPE_P(zv) == IS_OBJECT) {
		return (php_stream *) zend_fetch_resource2_ex(
			zv,
			"stream",
			php_file_le_stream(),
			php_file_le_pstream()
		);
	}

	return NULL;
}

static bool raidkon_stream_is_unified_wrapper(php_stream *stream)
{
	return stream
		&& stream->ops
		&& stream->ops->label
		&& strcmp(stream->ops->label, "raidkon unified") == 0;
}

static bool raidkon_stream_zv_to_native_pipe(zval *zv, zval *out)
{
	php_stream *stream;
	zend_object *handler;
	raidkon_resource_stream_object *intern;

	stream = raidkon_stream_from_zval(zv);
	if (!stream || !raidkon_unified_stream_is_native_backed_proc_pipe(stream)) {
		return 0;
	}

	handler = raidkon_unified_stream_handler_object(stream);
	handler = raidkon_unified_resource_stream_resolve_handler(handler);
	if (!handler) {
		return 0;
	}

	intern = raidkon_resource_stream_from_obj(handler);
	if (intern->closed || Z_TYPE(intern->rs) == IS_UNDEF) {
		return 0;
	}

	ZVAL_COPY(out, &intern->rs);

	return 1;
}

static bool raidkon_stream_array_all_native_backed_unified(zval *arr)
{
	zval *zv;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return 1;
	}

	if (zend_hash_num_elements(Z_ARRVAL_P(arr)) == 0) {
		return 1;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream = raidkon_stream_from_zval(zv);

		if (!stream || !raidkon_unified_stream_is_native_backed_proc_pipe(stream)) {
			return 0;
		}
	} ZEND_HASH_FOREACH_END();

	return 1;
}

static bool raidkon_stream_watch_all_native_backed_unified(zval *read, zval *write, zval *except)
{
	if (!raidkon_stream_has_watch_streams(read, write, except)) {
		return 0;
	}

	if (!raidkon_stream_array_all_native_backed_unified(read)
		|| !raidkon_stream_array_all_native_backed_unified(write)
		|| !raidkon_stream_array_all_native_backed_unified(except)) {
		return 0;
	}

	return 1;
}

static php_stream *raidkon_stream_zval_php_stream(zval *zv)
{
	php_stream *stream = NULL;

	if (!zv || Z_TYPE_P(zv) == IS_UNDEF) {
		return NULL;
	}

	if (Z_TYPE_P(zv) == IS_RESOURCE) {
		php_stream_from_zval_no_verify(stream, zv);
		return stream;
	}

	if (Z_TYPE_P(zv) == IS_OBJECT) {
		return (php_stream *) zend_fetch_resource2_ex(
			zv,
			"stream",
			php_file_le_stream(),
			php_file_le_pstream()
		);
	}

	return NULL;
}

static bool raidkon_stream_zval_same_stream_handle(zval *a, zval *b)
{
	php_stream *sa;
	php_stream *sb;

	if (Z_TYPE_P(a) == IS_RESOURCE && Z_TYPE_P(b) == IS_RESOURCE) {
		return Z_RES_P(a) == Z_RES_P(b);
	}

	if (Z_TYPE_P(a) == IS_OBJECT && Z_TYPE_P(b) == IS_OBJECT) {
		return Z_OBJ_P(a) == Z_OBJ_P(b);
	}

	sa = raidkon_stream_zval_php_stream(a);
	sb = raidkon_stream_zval_php_stream(b);

	return sa && sb && sa == sb;
}

typedef struct {
	zend_object *handler;
} raidkon_stream_select_handler_pin;

static raidkon_stream_select_handler_pin raidkon_stream_select_handler_pins[288];
static int raidkon_stream_select_handler_pin_count = 0;

static bool raidkon_stream_zval_same_stream_handle(zval *a, zval *b);

static void raidkon_stream_select_handler_pin_add(zend_object *handler)
{
	int i;

	if (!handler) {
		return;
	}

	for (i = 0; i < raidkon_stream_select_handler_pin_count; i++) {
		if (raidkon_stream_select_handler_pins[i].handler == handler) {
			return;
		}
	}

	if (raidkon_stream_select_handler_pin_count >= (int) (sizeof(raidkon_stream_select_handler_pins)
			/ sizeof(raidkon_stream_select_handler_pins[0]))) {
		return;
	}

	GC_ADDREF(handler);
	raidkon_stream_select_handler_pins[raidkon_stream_select_handler_pin_count].handler = handler;
	raidkon_stream_select_handler_pin_count++;
}

static void raidkon_stream_select_handler_pins_release_for(zend_object *handler)
{
	int i;

	if (!handler) {
		return;
	}

	for (i = 0; i < raidkon_stream_select_handler_pin_count; i++) {
		if (raidkon_stream_select_handler_pins[i].handler != handler) {
			continue;
		}

		GC_DELREF(handler);
		raidkon_stream_select_handler_pin_count--;
		if (i < raidkon_stream_select_handler_pin_count) {
			memmove(
				&raidkon_stream_select_handler_pins[i],
				&raidkon_stream_select_handler_pins[i + 1],
				(size_t) (raidkon_stream_select_handler_pin_count - i)
					* sizeof(raidkon_stream_select_handler_pins[0])
			);
		}
		return;
	}
}

static void raidkon_stream_select_rs_pins_release(void)
{
	int i;

	for (i = 0; i < raidkon_stream_select_handler_pin_count; i++) {
		zend_object *handler = raidkon_stream_select_handler_pins[i].handler;

		if (handler) {
			GC_DELREF(handler);
		}
	}
	raidkon_stream_select_handler_pin_count = 0;
}

static void raidkon_stream_pin_native_rs_from_array(zval *arr)
{
	zval *zv;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream;
		zend_object *handler;
		raidkon_resource_stream_object *intern;

		stream = raidkon_stream_from_zval(zv);
		if (!stream || !raidkon_unified_stream_is_native_backed_proc_pipe(stream)) {
			continue;
		}

		handler = raidkon_unified_stream_handler_object(stream);
		handler = raidkon_unified_resource_stream_resolve_handler(handler);
		if (!handler) {
			continue;
		}

		intern = raidkon_resource_stream_from_obj(handler);
		if (!intern->closed && Z_TYPE(intern->rs) != IS_UNDEF) {
			raidkon_stream_select_handler_pin_add(handler);
		}
	} ZEND_HASH_FOREACH_END();
}

static void raidkon_stream_pin_native_rs_from_watch_arrays(zval *read, zval *write, zval *except)
{
	raidkon_stream_pin_native_rs_from_array(read);
	raidkon_stream_pin_native_rs_from_array(write);
	raidkon_stream_pin_native_rs_from_array(except);
}

static void raidkon_stream_select_pin_all_embed_proc_handlers(void)
{
	zend_ulong handle;
	zval *entry_zv;

	if (!raidkon_stream_is_embed_host() || !raidkon_embed_proc_unified_registry_inited) {
		return;
	}

	ZEND_HASH_FOREACH_NUM_KEY_VAL(&raidkon_embed_proc_unified_registry, handle, entry_zv) {
		raidkon_embed_proc_unified_entry *entry;
		zend_object *resolved;

		entry = Z_PTR_P(entry_zv);
		if (!entry || !entry->handler || entry->user_fclosed) {
			continue;
		}

		resolved = raidkon_unified_resource_stream_resolve_handler(entry->handler);
		if (!resolved) {
			continue;
		}

		raidkon_stream_select_handler_pin_add(resolved);
	} ZEND_HASH_FOREACH_END();
}

static bool raidkon_stream_export_native_select_array(zval *src, zval *dst)
{
	zend_ulong idx;
	zend_string *key;
	zval *zv;

	if (!src || Z_TYPE_P(src) != IS_ARRAY) {
		ZVAL_NULL(dst);

		return 1;
	}

	array_init(dst);
	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(src), idx, key, zv) {
		zval native_zv;

		if (!raidkon_stream_zv_to_native_pipe(zv, &native_zv)) {
			zval_ptr_dtor(dst);
			ZVAL_UNDEF(dst);

			return 0;
		}
		if (key) {
			add_assoc_zval(dst, ZSTR_VAL(key), &native_zv);
		} else {
			add_index_zval(dst, (zend_long) idx, &native_zv);
		}
	} ZEND_HASH_FOREACH_END();

	return 1;
}

static bool raidkon_stream_native_resource_in_array(zval *native_zv, zval *arr)
{
	zval *candidate;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return 0;
	}

	if (Z_TYPE_P(native_zv) != IS_RESOURCE && Z_TYPE_P(native_zv) != IS_OBJECT) {
		return 0;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), candidate) {
		if (raidkon_stream_zval_same_stream_handle(native_zv, candidate)) {
			return 1;
		}
	} ZEND_HASH_FOREACH_END();

	return 0;
}

static void raidkon_stream_release_native_select_array(zval *arr)
{
	zval *zv;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		if (Z_TYPE_P(zv) == IS_RESOURCE && Z_RES_P(zv) != NULL) {
			GC_ADDREF(Z_RES_P(zv));
		} else if (Z_TYPE_P(zv) == IS_OBJECT) {
			GC_ADDREF(Z_OBJ_P(zv));
		}
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(arr);
}

static void raidkon_stream_prune_unified_to_native_ready(zval *unified_arr, zval *native_ready_arr)
{
	zend_ulong idx;
	zend_string *key;
	zval *zv;
	zval native_zv;
	zend_ulong remove_idx[96];
	zend_string *remove_keys[96];
	bool remove_key_is_str[96];
	int remove_count = 0;
	int i;

	if (!unified_arr || Z_TYPE_P(unified_arr) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(unified_arr), idx, key, zv) {
		bool keep = 0;

		if (raidkon_stream_zv_to_native_pipe(zv, &native_zv)) {
			keep = raidkon_stream_native_resource_in_array(&native_zv, native_ready_arr);
			zval_ptr_dtor(&native_zv);
		}

		if (keep || remove_count >= 96) {
			continue;
		}

		if (key) {
			remove_keys[remove_count] = key;
			remove_key_is_str[remove_count] = 1;
		} else {
			remove_idx[remove_count] = idx;
			remove_key_is_str[remove_count] = 0;
		}
		remove_count++;
	} ZEND_HASH_FOREACH_END();

	for (i = 0; i < remove_count; i++) {
		if (remove_key_is_str[i]) {
			zend_hash_del(Z_ARRVAL_P(unified_arr), remove_keys[i]);
		} else {
			zend_hash_index_del(Z_ARRVAL_P(unified_arr), remove_idx[i]);
		}
	}
}

static bool raidkon_stream_array_has_unified_io(zval *arr)
{
	zval *zv;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return 0;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream = raidkon_stream_from_zval(zv);

		if (stream && raidkon_unified_stream_is_io_selectable(stream)) {
			return 1;
		}
	} ZEND_HASH_FOREACH_END();

	return 0;
}

static bool raidkon_stream_watch_has_unified_io(zval *read, zval *write, zval *except)
{
	return raidkon_stream_array_has_unified_io(read)
		|| raidkon_stream_array_has_unified_io(write)
		|| raidkon_stream_array_has_unified_io(except);
}

static bool raidkon_stream_watch_all_unified_io(zval *read, zval *write, zval *except)
{
	zval *arrays[3];
	uint32_t i;

	if (!raidkon_stream_watch_has_unified_io(read, write, except)) {
		return 0;
	}

	arrays[0] = read;
	arrays[1] = write;
	arrays[2] = except;

	for (i = 0; i < 3; i++) {
		zval *arr = arrays[i];
		zval *zv;

		if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
			continue;
		}

		ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
			php_stream *stream = raidkon_stream_from_zval(zv);

			if (!stream || !raidkon_unified_stream_is_io_selectable(stream)) {
				return 0;
			}
		} ZEND_HASH_FOREACH_END();
	}

	return 1;
}

static bool raidkon_stream_array_all_native(zval *arr)
{
	zval *zv;
	bool has_stream = 0;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return 1;
	}

	if (zend_hash_num_elements(Z_ARRVAL_P(arr)) == 0) {
		return 1;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream = NULL;

		if (Z_TYPE_P(zv) != IS_RESOURCE) {
			return 0;
		}

		php_stream_from_zval_no_verify(stream, zv);
		if (!stream) {
			return 0;
		}

		if (raidkon_stream_is_unified_wrapper(stream)) {
			return 0;
		}

		has_stream = 1;
		if (raidkon_unified_stream_is_io_selectable(stream)) {
			return 0;
		}
	} ZEND_HASH_FOREACH_END();

	return has_stream;
}

static bool raidkon_stream_watch_all_native(zval *read, zval *write, zval *except)
{
	if (!raidkon_stream_has_watch_streams(read, write, except)) {
		return 0;
	}

	if (!raidkon_stream_array_all_native(read)
		|| !raidkon_stream_array_all_native(write)
		|| !raidkon_stream_array_all_native(except)) {
		return 0;
	}

	return (read && Z_TYPE_P(read) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(read)) > 0)
		|| (write && Z_TYPE_P(write) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(write)) > 0)
		|| (except && Z_TYPE_P(except) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(except)) > 0);
}

static bool raidkon_stream_embed_handler_select_ready(
	zval *stream_zv,
	bool watch_read,
	bool watch_write,
	bool watch_except
)
{
	zval args[1], meta, ret;
	zend_object *handler;
	const char *method = NULL;

	if (!raidkon_stream_is_embed_host() || Z_TYPE_P(stream_zv) != IS_RESOURCE) {
		return false;
	}

	/* Avoid PHP handler re-entry during embed stream_select (CGO / nested worker). */
	if (raidkon_stream_select_depth_active()) {
		return watch_write;
	}

	/* Before first stream_select: defer nested worker start until pipe I/O. */
	if (raidkon_stream_embed_has_deferred_proc_local()) {
		return watch_write;
	}

	ZVAL_COPY(&args[0], stream_zv);
	if (raidkon_stream_call_php("stream_get_meta_data", &meta, 1, args) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		return false;
	}
	zval_ptr_dtor(&args[0]);

	{
		zval *wd = zend_hash_str_find(Z_ARRVAL(meta), "wrapper_data", sizeof("wrapper_data") - 1);
		if (!wd || Z_TYPE_P(wd) != IS_OBJECT) {
			zval_ptr_dtor(&meta);
			return false;
		}
		handler = Z_OBJ_P(wd);
	}

	if (watch_write) {
		method = "isWritableForSelect";
	} else if (watch_read) {
		method = "isReadableForSelect";
	} else if (watch_except) {
		method = "isExceptForSelect";
	}
	if (!method) {
		zval_ptr_dtor(&meta);
		return false;
	}

	zend_call_method(handler, handler->ce, NULL, method, strlen(method), &ret, 0, NULL, NULL);
	bool ready = !EG(exception) && Z_TYPE(ret) == IS_TRUE;
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&meta);

	return ready;
}

static int raidkon_stream_select_filter_ready(
	zval *arr,
	bool watch_read,
	bool watch_write,
	bool watch_except,
	bool prune_not_ready
)
{
	zend_ulong idx;
	zend_string *key;
	zval *zv;
	zend_ulong remove_idx[96];
	zend_string *remove_keys[96];
	bool remove_key_is_str[96];
	int remove_count = 0;
	int ready_count = 0;
	int i;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return 0;
	}

	/* Embed phpbin: proc stdin pipes stay writable until nested eval (buffered in PHP). */
	if (watch_write && raidkon_stream_is_embed_host()
		&& zend_hash_num_elements(Z_ARRVAL_P(arr)) > 0) {
		return (int) zend_hash_num_elements(Z_ARRVAL_P(arr));
	}

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL_P(arr), idx, key, zv) {
		php_stream *stream = raidkon_stream_from_zval(zv);
		bool checked = false;
		bool is_ready = false;

		if (stream && raidkon_unified_stream_is_io_selectable(stream)) {
			raidkon_unified_stream_sync_poll_pipe(stream, watch_write);
			is_ready = raidkon_unified_stream_check_select_ready(
				stream, watch_read, watch_write, watch_except);
			checked = true;
		} else if (raidkon_stream_is_embed_host()) {
			is_ready = raidkon_stream_embed_handler_select_ready(zv, watch_read, watch_write, watch_except);
			checked = true;
		}

		if (!checked) {
			continue;
		}

		if (is_ready) {
			ready_count++;
			continue;
		}

		if (!prune_not_ready) {
			continue;
		}

		if (remove_count >= 96) {
			continue;
		}

		if (key) {
			remove_keys[remove_count] = key;
			remove_key_is_str[remove_count] = 1;
		} else {
			remove_idx[remove_count] = idx;
			remove_key_is_str[remove_count] = 0;
		}
		remove_count++;
	} ZEND_HASH_FOREACH_END();

	for (i = 0; i < remove_count; i++) {
		if (remove_key_is_str[i]) {
			zend_hash_del(Z_ARRVAL_P(arr), remove_keys[i]);
		} else {
			zend_hash_index_del(Z_ARRVAL_P(arr), remove_idx[i]);
		}
	}

	return ready_count;
}

static void raidkon_stream_select_sync_watch_array(
	zval *arr,
	bool watch_read,
	bool watch_write,
	bool watch_except
)
{
	zval *zv;

	(void) watch_read;
	(void) watch_except;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream = raidkon_stream_from_zval(zv);

		if (stream && raidkon_unified_stream_is_io_selectable(stream)) {
			raidkon_unified_stream_sync_poll_pipe(stream, watch_write);
		}
	} ZEND_HASH_FOREACH_END();
}

static void raidkon_stream_select_sync_watch_arrays(zval *read, zval *write, zval *except)
{
	raidkon_stream_select_sync_watch_array(read, 1, 0, 0);
	raidkon_stream_select_sync_watch_array(write, 0, 1, 0);
	raidkon_stream_select_sync_watch_array(except, 0, 0, 1);
}

typedef struct {
	zval *stream_zv;
	bool watch_read;
	bool watch_write;
	bool watch_except;
} raidkon_stream_select_watch;

static int raidkon_stream_select_collect_poll(
	zval *arr,
	bool watch_read,
	bool watch_write,
	bool watch_except,
	struct pollfd *pfds,
	raidkon_stream_select_watch *watches,
	int max_fds
)
{
	zval *zv;
	int nfds = 0;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return 0;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream;
		int fd;

		if (nfds >= max_fds) {
			break;
		}

		stream = raidkon_stream_from_zval(zv);
		if (!stream || !raidkon_unified_stream_is_io_selectable(stream)) {
			continue;
		}

		fd = raidkon_unified_stream_select_poll_fd(stream, watch_write);
		if (fd < 0) {
			continue;
		}

		pfds[nfds].fd = fd;
		pfds[nfds].events = watch_write ? POLLOUT : (short) (POLLIN | POLLPRI);
		pfds[nfds].revents = 0;
		watches[nfds].stream_zv = zv;
		watches[nfds].watch_read = watch_read;
		watches[nfds].watch_write = watch_write;
		watches[nfds].watch_except = watch_except;
		nfds++;
	} ZEND_HASH_FOREACH_END();

	return nfds;
}

static void raidkon_stream_select_clear_array(zval *arr)
{
	if (arr && Z_TYPE_P(arr) == IS_ARRAY) {
		HashTable *ht = Z_ARRVAL_P(arr);

		/* By-ref watch arrays may alias zend_empty_array (GC_IMMUTABLE, libphp r--p).
		 * zend_hash_clean zeroes nNumUsed — write faults on immutable table. */
		if (GC_FLAGS(ht) & GC_IMMUTABLE) {
			return;
		}
		zend_hash_clean(ht);
	}
}

typedef int (*rcg_embed_global_poll_wake_r_fd_fn)(void);
static rcg_embed_global_poll_wake_r_fd_fn raidkon_stream_global_poll_wake_r_fd = NULL;

static int raidkon_stream_embed_global_poll_wake_r_fd(void)
{
	if (!raidkon_stream_global_poll_wake_r_fd) {
		raidkon_stream_global_poll_wake_r_fd = (rcg_embed_global_poll_wake_r_fd_fn) dlsym(
			RTLD_DEFAULT,
			"rcg_embed_global_poll_wake_r_fd"
		);
	}

	if (!raidkon_stream_global_poll_wake_r_fd) {
		return -1;
	}

	return raidkon_stream_global_poll_wake_r_fd();
}

static void raidkon_stream_drain_poll_r_fd(int fd)
{
	char buf[64];

	if (fd < 0) {
		return;
	}

	for (;;) {
		ssize_t n = read(fd, buf, sizeof(buf));
		if (n <= 0) {
			break;
		}
	}
}

static int raidkon_stream_select_append_global_wake_poll(struct pollfd *pfds, int nfds, int max_fds)
{
	int wake_fd = raidkon_stream_embed_global_poll_wake_r_fd();

	if (wake_fd >= 0 && nfds < max_fds) {
		pfds[nfds].fd = wake_fd;
		pfds[nfds].events = POLLIN;
		pfds[nfds].revents = 0;
		nfds++;
	}

	return nfds;
}

static bool raidkon_stream_select_pollfds_have_poll_r_wake(struct pollfd *pfds, int nfds, int global_wake_fd)
{
	int i;

	for (i = 0; i < nfds; i++) {
		if (pfds[i].events != POLLIN) {
			continue;
		}
		if (!(pfds[i].revents & (POLLIN | POLLPRI | POLLERR | POLLHUP))) {
			continue;
		}
		if (global_wake_fd >= 0 && pfds[i].fd == global_wake_fd) {
			return true;
		}
		/* Per-endpoint poll_r (POLLIN-only, not native POLLIN|POLLPRI). */
		return true;
	}

	return false;
}

typedef void (*rcg_embed_post_poll_relay_on_php_thread_fn)(void);

static rcg_embed_post_poll_relay_on_php_thread_fn raidkon_stream_post_poll_relay_fn = NULL;
static bool raidkon_stream_post_poll_relay_resolved = false;

static rcg_embed_post_poll_relay_on_php_thread_fn raidkon_stream_post_poll_relay_resolve(void)
{
	if (!raidkon_stream_post_poll_relay_resolved) {
		raidkon_stream_post_poll_relay_fn = (rcg_embed_post_poll_relay_on_php_thread_fn) dlsym(
			RTLD_DEFAULT,
			"rcg_embed_post_poll_relay_on_php_thread"
		);
		raidkon_stream_post_poll_relay_resolved = true;
	}

	return raidkon_stream_post_poll_relay_fn;
}

static int raidkon_stream_select_collect_native_backed_poll(
	zval *arr,
	bool watch_read,
	bool watch_write,
	bool watch_except,
	struct pollfd *pfds,
	int nfds,
	int max_fds
);

static void raidkon_stream_select_embed_post_poll_wake_relay(struct pollfd *pfds, int nfds)
{
	rcg_embed_post_poll_relay_on_php_thread_fn relay_fn;
	int i;

	for (i = 0; i < nfds; i++) {
		if (pfds[i].revents & POLLIN) {
			raidkon_stream_drain_poll_r_fd(pfds[i].fd);
		} else if (pfds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) {
			raidkon_stream_drain_poll_r_fd(pfds[i].fd);
		}
	}

	relay_fn = raidkon_stream_post_poll_relay_resolve();
	if (relay_fn != NULL) {
		relay_fn();
		return;
	}
	raidkon_unified_stream_embed_pump_stdout_stderr_relays_post_poll_wake();
}

static void raidkon_stream_select_embed_blocking_wait(
	zval *read,
	zval *write,
	zval *except,
	zend_long sec,
	zend_long usec
)
{
	struct pollfd pfds[96];
	raidkon_stream_select_watch watches[96];
	int nfds;
	int timeout_ms;
	int global_wake_fd;
	int poll_result;

	if (sec == 0 && usec == 0) {
		return;
	}

	timeout_ms = (int) (sec * 1000 + usec / 1000);
	if (timeout_ms <= 0 && (sec > 0 || usec > 0)) {
		timeout_ms = 1;
	}

	if (raidkon_stream_is_embed_host()) {
		raidkon_unified_stream_embed_pump_stdout_stderr_relays();
		raidkon_unified_stream_signal_registered_endpoint_polls();
	}

	nfds = 0;
	raidkon_stream_select_sync_watch_arrays(read, write, except);
	nfds += raidkon_stream_select_collect_poll(read, 1, 0, 0, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_poll(write, 0, 1, 0, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_poll(except, 0, 0, 1, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_native_backed_poll(read, 1, 0, 0, pfds, nfds, 96);
	nfds += raidkon_stream_select_collect_native_backed_poll(write, 0, 1, 0, pfds, nfds, 96);
	nfds += raidkon_stream_select_collect_native_backed_poll(except, 0, 0, 1, pfds, nfds, 96);
	nfds = raidkon_stream_select_append_global_wake_poll(pfds, nfds, 96);

	global_wake_fd = raidkon_stream_embed_global_poll_wake_r_fd();

	for (;;) {
		if (nfds == 0) {
			poll_result = poll(NULL, 0, timeout_ms);
		} else {
			poll_result = poll(pfds, (nfds_t) nfds, timeout_ms);
		}
		if (poll_result >= 0) {
			if (poll_result > 0 && nfds > 0
				&& raidkon_stream_select_pollfds_have_poll_r_wake(pfds, nfds, global_wake_fd)) {
				raidkon_stream_select_embed_post_poll_wake_relay(pfds, nfds);
			} else if (raidkon_stream_is_embed_host()) {
				raidkon_unified_stream_embed_pump_stdout_stderr_relays();
			}
			return;
		}
		if (errno != EINTR) {
			return;
		}
	}
}

static int raidkon_stream_select_collect_native_backed_poll(
	zval *arr,
	bool watch_read,
	bool watch_write,
	bool watch_except,
	struct pollfd *pfds,
	int nfds,
	int max_fds
)
{
	zval *zv;
	int native_fd;
	int wake_fd;

	(void) watch_read;
	(void) watch_except;

	if (!arr || Z_TYPE_P(arr) != IS_ARRAY) {
		return nfds;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(arr), zv) {
		php_stream *stream;

		if (nfds >= max_fds) {
			break;
		}

		stream = raidkon_stream_from_zval(zv);
		if (!stream || !raidkon_unified_stream_is_native_backed_proc_pipe(stream)) {
			continue;
		}

		native_fd = raidkon_unified_stream_select_poll_fd(stream, watch_write);
		if (native_fd >= 0 && nfds < max_fds) {
			pfds[nfds].fd = native_fd;
			pfds[nfds].events = watch_write ? POLLOUT : (short) (POLLIN | POLLPRI);
			pfds[nfds].revents = 0;
			nfds++;
		}

		wake_fd = raidkon_unified_stream_select_wake_poll_fd(stream);
		if (wake_fd >= 0 && nfds < max_fds) {
			pfds[nfds].fd = wake_fd;
			pfds[nfds].events = POLLIN;
			pfds[nfds].revents = 0;
			nfds++;
		}
	} ZEND_HASH_FOREACH_END();

	return nfds;
}

static zend_result raidkon_stream_select_native_backed_embed(
	zval *read,
	zval *write,
	zval *except,
	zend_long sec,
	zend_long usec,
	zval *return_value
)
{
	struct pollfd pfds[96];
	int nfds;
	int ready_count;
	int timeout_ms;
	int poll_result = -1;
	double deadline;

	raidkon_unified_stream_embed_pump_stdout_stderr_relays();

	ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0, 0);
	ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0, 0);
	ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1, 0);

	if (ready_count > 0) {
		(void) raidkon_stream_select_filter_ready(read, 1, 0, 0, 1);
		(void) raidkon_stream_select_filter_ready(write, 0, 1, 0, 1);
		(void) raidkon_stream_select_filter_ready(except, 0, 0, 1, 1);
		ZVAL_LONG(return_value, ready_count);
		return SUCCESS;
	}

	if (!raidkon_stream_has_watch_streams(read, write, except)) {
		ZVAL_LONG(return_value, 0);
		return SUCCESS;
	}

	if (sec == 0 && usec == 0) {
		raidkon_stream_select_clear_array(read);
		raidkon_stream_select_clear_array(write);
		raidkon_stream_select_clear_array(except);
		ZVAL_LONG(return_value, 0);
		return SUCCESS;
	}

	deadline = raidkon_stream_now_seconds() + (double) sec + (double) usec / 1000000.0;

	for (;;) {
		double remaining;
		zend_long wait_sec;
		zend_long wait_usec;

		remaining = deadline - raidkon_stream_now_seconds();
		if (remaining <= 0.0) {
			raidkon_stream_select_clear_array(read);
			raidkon_stream_select_clear_array(write);
			raidkon_stream_select_clear_array(except);
			ZVAL_LONG(return_value, 0);
			return SUCCESS;
		}

		timeout_ms = (int) (remaining * 1000.0);
		if (timeout_ms <= 0) {
			timeout_ms = 1;
		}

		wait_sec = (zend_long) floor(remaining);
		wait_usec = (zend_long) round((remaining - (double) wait_sec) * 1000000.0);
		if (wait_usec >= 1000000) {
			wait_sec++;
			wait_usec -= 1000000;
		}

		nfds = 0;
		raidkon_stream_select_sync_watch_arrays(read, write, except);
		raidkon_unified_stream_signal_registered_endpoint_polls();
		nfds += raidkon_stream_select_collect_native_backed_poll(
			read, 1, 0, 0, pfds, nfds, 96);
		nfds += raidkon_stream_select_collect_native_backed_poll(
			write, 0, 1, 0, pfds, nfds, 96);
		nfds += raidkon_stream_select_collect_native_backed_poll(
			except, 0, 0, 1, pfds, nfds, 96);
		nfds = raidkon_stream_select_append_global_wake_poll(pfds, nfds, 96);

		if (nfds == 0) {
			raidkon_stream_select_embed_blocking_wait(read, write, except, wait_sec, wait_usec);
			poll_result = -1;
		} else {
			int global_wake_fd = raidkon_stream_embed_global_poll_wake_r_fd();
			int pre_poll;

			pre_poll = poll(pfds, (nfds_t) nfds, 0);
			if (pre_poll > 0
				&& raidkon_stream_select_pollfds_have_poll_r_wake(pfds, nfds, global_wake_fd)
			) {
				raidkon_stream_select_embed_post_poll_wake_relay(pfds, nfds);
				poll_result = pre_poll;
			} else {
				for (;;) {
					poll_result = poll(pfds, (nfds_t) nfds, timeout_ms);
					if (poll_result >= 0) {
						break;
					}
					if (errno != EINTR) {
						raidkon_stream_select_clear_array(read);
						raidkon_stream_select_clear_array(write);
						raidkon_stream_select_clear_array(except);
						ZVAL_LONG(return_value, 0);
						return SUCCESS;
					}
				}
				if (poll_result > 0
					&& raidkon_stream_select_pollfds_have_poll_r_wake(pfds, nfds, global_wake_fd)
				) {
					raidkon_stream_select_embed_post_poll_wake_relay(pfds, nfds);
				} else if (poll_result > 0) {
					raidkon_unified_stream_embed_pump_stdout_stderr_relays();
				}
			}
		}

		raidkon_stream_select_sync_watch_arrays(read, write, except);
		ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0, 1);
		ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0, 1);
		ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1, 1);

		if (ready_count > 0) {
			ZVAL_LONG(return_value, ready_count);
			return SUCCESS;
		}

		if (nfds > 0 && poll_result == 0) {
			typedef int (*rcg_deferred_bridge_flush_pending_fn)(void);
			typedef int (*rcg_proc_status_relay_pump_needed_fn)(void);
			static rcg_deferred_bridge_flush_pending_fn deferred_pending_fn = NULL;
			static rcg_proc_status_relay_pump_needed_fn relay_pump_needed_fn = NULL;
			static int post_poll_probe_resolved = 0;
			bool post_poll_relay_needed = false;

			if (!post_poll_probe_resolved) {
				deferred_pending_fn = (rcg_deferred_bridge_flush_pending_fn) dlsym(
					RTLD_DEFAULT,
					"rcg_embed_deferred_bridge_flush_pending"
				);
				relay_pump_needed_fn = (rcg_proc_status_relay_pump_needed_fn) dlsym(
					RTLD_DEFAULT,
					"rcg_embed_bridge_proc_status_relay_pump_needed"
				);
				post_poll_probe_resolved = 1;
			}
			if (deferred_pending_fn != NULL && deferred_pending_fn() > 0) {
				post_poll_relay_needed = true;
			} else if (relay_pump_needed_fn != NULL && relay_pump_needed_fn()) {
				post_poll_relay_needed = true;
			}
			if (post_poll_relay_needed) {
				raidkon_stream_select_embed_post_poll_wake_relay(pfds, nfds);
				raidkon_stream_select_sync_watch_arrays(read, write, except);
				ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0, 1);
				ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0, 1);
				ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1, 1);
				if (ready_count > 0) {
					ZVAL_LONG(return_value, ready_count);
					return SUCCESS;
				}
			}

			raidkon_stream_select_clear_array(read);
			raidkon_stream_select_clear_array(write);
			raidkon_stream_select_clear_array(except);
			ZVAL_LONG(return_value, 0);
			return SUCCESS;
		}
	}
}

static zend_result raidkon_stream_select_embed_unified(
	zval *read,
	zval *write,
	zval *except,
	zend_long sec,
	zend_long usec,
	zval *return_value
)
{
	struct pollfd pfds[96];
	raidkon_stream_select_watch watches[96];
	int nfds;
	int ready_count;
	int timeout_ms;
	int poll_result;

	if (raidkon_stream_is_embed_host()) {
		raidkon_unified_stream_embed_pump_stdout_stderr_relays();
	}

	ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0, 0);
	ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0, 0);
	ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1, 0);

	if (ready_count > 0) {
		(void) raidkon_stream_select_filter_ready(read, 1, 0, 0, 1);
		(void) raidkon_stream_select_filter_ready(write, 0, 1, 0, 1);
		(void) raidkon_stream_select_filter_ready(except, 0, 0, 1, 1);
		ZVAL_LONG(return_value, ready_count);
		return SUCCESS;
	}

	if (!raidkon_stream_has_watch_streams(read, write, except)) {
		ZVAL_LONG(return_value, 0);
		return SUCCESS;
	}

	if (sec == 0 && usec == 0) {
		raidkon_stream_select_clear_array(read);
		raidkon_stream_select_clear_array(write);
		raidkon_stream_select_clear_array(except);
		ZVAL_LONG(return_value, 0);
		return SUCCESS;
	}

	timeout_ms = (int) (sec * 1000 + usec / 1000);
	if (timeout_ms <= 0 && (sec > 0 || usec > 0)) {
		timeout_ms = 1;
	}

	nfds = 0;
	raidkon_stream_select_sync_watch_arrays(read, write, except);
	nfds += raidkon_stream_select_collect_poll(read, 1, 0, 0, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_poll(write, 0, 1, 0, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_poll(except, 0, 0, 1, pfds + nfds, watches + nfds, 96 - nfds);

	if (nfds == 0) {
		/* Handler-only watches: no internal poll fds — outer loop retries until deadline. */
		if (sec > 0 || usec > 0) {
			ZVAL_LONG(return_value, 0);
			return SUCCESS;
		}
		raidkon_stream_select_clear_array(read);
		raidkon_stream_select_clear_array(write);
		raidkon_stream_select_clear_array(except);
		ZVAL_LONG(return_value, 0);
		return SUCCESS;
	}

	for (;;) {
		poll_result = poll(pfds, (nfds_t) nfds, timeout_ms);
		if (poll_result >= 0) {
			break;
		}
		if (errno != EINTR) {
			raidkon_stream_select_clear_array(read);
			raidkon_stream_select_clear_array(write);
			raidkon_stream_select_clear_array(except);
			ZVAL_LONG(return_value, 0);
			return SUCCESS;
		}
	}

	raidkon_stream_select_sync_watch_arrays(read, write, except);

	ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0, 1);
	ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0, 1);
	ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1, 1);

	ZVAL_LONG(return_value, ready_count);
	return SUCCESS;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_toResource, 0, 1, MAY_BE_RESOURCE)
	ZEND_ARG_INFO(0, res)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_os_proc_pipe_pair, 0, 1, MAY_BE_ARRAY|MAY_BE_FALSE)
	ZEND_ARG_TYPE_INFO(0, writeDirection, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_embed_pump_stdin_relays, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_embed_mark_proc_pipe_relay_closed, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, procFd, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_stream_embed_mark_proc_pipe_relay_closed)
{
	zend_long proc_fd;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(proc_fd)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_embed_proc_pipe_mark_relay_closed((int) proc_fd);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_embed_register_proc_pipe_bridge_endpoint, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, procStream, IS_OBJECT, 0)
	ZEND_ARG_TYPE_INFO(0, endpointId, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_stream_embed_register_proc_pipe_bridge_endpoint)
{
	zend_object *proc_stream;
	zend_long endpoint_id;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJ(proc_stream)
		Z_PARAM_LONG(endpoint_id)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_unified_embed_proc_pipe_set_bridge_endpoint(proc_stream, (int) endpoint_id);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_embed_select_depth_active, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

PHP_FUNCTION(raidkon_unified_polyfill_stream_embed_select_depth_active)
{
	ZEND_PARSE_PARAMETERS_NONE();

	if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
		fprintf(stderr, "[embed] embedSelectDepthActive c_depth=%d\n", raidkon_stream_select_depth_local);
		fflush(stderr);
	}

	RETURN_BOOL(raidkon_unified_stream_select_depth_active());
}

PHP_FUNCTION(raidkon_unified_polyfill_stream_embed_pump_stdin_relays)
{
	ZEND_PARSE_PARAMETERS_NONE();

	raidkon_unified_stream_embed_pump_stdin_relays();
}

static void raidkon_unified_set_fd_nonblocking(int fd)
{
	int flags = fcntl(fd, F_GETFL, 0);

	if (flags != -1) {
		(void) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	}
}

PHP_FUNCTION(raidkon_unified_polyfill_stream_os_proc_pipe_pair)
{
	zend_bool write_direction = 0;
	int fds[2];
	int proc_fd;
	int relay_fd;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_BOOL(write_direction)
	ZEND_PARSE_PARAMETERS_END();

	if (pipe(fds) != 0) {
		if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
			fprintf(stderr, "[embed] osProcPipePair pipe() errno=%d\n", errno);
			fflush(stderr);
		}
		RETURN_FALSE;
	}

	if (write_direction) {
		proc_fd = fds[1];
		relay_fd = fds[0];
	} else {
		proc_fd = fds[0];
		relay_fd = fds[1];
	}

	raidkon_unified_set_fd_nonblocking(relay_fd);

	array_init(return_value);
	add_index_long(return_value, 0, (zend_long) proc_fd);
	add_index_long(return_value, 1, (zend_long) relay_fd);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_polyfill_close_fd, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, fd, IS_LONG, 0)
ZEND_END_ARG_INFO()

/* raidkon\unified\polyfill\stream\closeProcPipeFd закрывает сырой fd.
 *
 * Нужен после fopen('php://fd/N'): тот делает dup(), а исходный N остаётся
 * открытым. Из PHP закрыть номер напрямую нечем — fclose работает с потоком,
 * а не с дескриптором, поэтому закрытие делается здесь. */
PHP_FUNCTION(raidkon_unified_polyfill_stream_close_proc_pipe_fd)
{
	zend_long fd;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(fd)
	ZEND_PARSE_PARAMETERS_END();

	if (fd < 0 || fd > INT_MAX) {
		RETURN_FALSE;
	}

	RETURN_BOOL(close((int) fd) == 0);
}

PHP_FUNCTION(raidkon_unified_polyfill_stream_to_resource)
{
	zval *res;
	zend_class_entry *native_iface = raidkon_unified_polyfill_native_backed_stream_interface_ce;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(res)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_stream_is_php_stream_handle(res)) {
		RETURN_ZVAL(res, 1, 0);
	}

	if (Z_TYPE_P(res) == IS_OBJECT && raidkon_unified_resource_stream_ce
		&& instanceof_function(Z_OBJCE_P(res), raidkon_unified_resource_stream_ce)) {
		raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(res));
		zval create_args[1], create_ret;

		if (Z_TYPE(intern->unified_resource) == IS_RESOURCE
			|| raidkon_stream_is_php_stream_handle(&intern->unified_resource)) {
			RETURN_ZVAL(&intern->unified_resource, 1, 0);
		}

		ZVAL_COPY(&create_args[0], res);
		if (raidkon_stream_call_user(
			"raidkon\\unified\\polyfill\\stream\\createResource",
			&create_ret,
			1,
			create_args
		) == SUCCESS && Z_TYPE(create_ret) == IS_RESOURCE) {
			ZVAL_COPY(&intern->unified_resource, &create_ret);
			RETVAL_COPY_VALUE(&create_ret);
		} else {
			RETURN_NULL();
		}
		zval_ptr_dtor(&create_args[0]);
		return;
	}

	if (native_iface && Z_TYPE_P(res) == IS_OBJECT
		&& instanceof_function(Z_OBJCE_P(res), native_iface)) {
		zval ret, arg1, arg2;

		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		zend_call_method(Z_OBJ_P(res), Z_OBJCE_P(res), NULL, "getNativeResource", sizeof("getNativeResource") - 1, &ret, 0, &arg1, &arg2);
		RETVAL_COPY_VALUE(&ret);
		return;
	}

	if (Z_TYPE_P(res) == IS_OBJECT && instanceof_function(Z_OBJCE_P(res), raidkon_unified_stream_interface_ce)) {
		zval of_args[1], of_ret, create_args[1], create_ret;
		zend_function *of_fn;

		of_fn = zend_hash_str_find_ptr(
			&raidkon_unified_proxy_native_stream_ce->function_table,
			"of",
			sizeof("of") - 1
		);
		if (!of_fn) {
			RETURN_NULL();
		}

		ZVAL_COPY(&of_args[0], res);
		zend_call_known_function(of_fn, NULL, raidkon_unified_proxy_native_stream_ce, &of_ret, 1, of_args, NULL);
		zval_ptr_dtor(&of_args[0]);
		if (Z_TYPE(of_ret) != IS_OBJECT) {
			zval_ptr_dtor(&of_ret);
			RETURN_NULL();
		}

		ZVAL_COPY(&create_args[0], &of_ret);
		if (raidkon_stream_call_user(
			"raidkon\\unified\\polyfill\\stream\\createResource",
			&create_ret,
			1,
			create_args
		) == SUCCESS && Z_TYPE(create_ret) == IS_RESOURCE) {
			RETVAL_COPY_VALUE(&create_ret);
		} else {
			zval_ptr_dtor(&create_args[0]);
			zval_ptr_dtor(&of_ret);
			RETURN_NULL();
		}
		zval_ptr_dtor(&create_args[0]);
		zval_ptr_dtor(&of_ret);
		return;
	}

	if (Z_TYPE_P(res) == IS_OBJECT
		&& instanceof_function(Z_OBJCE_P(res), raidkon_unified_polyfill_directory_stream_interface_ce)) {
		zval create_args[1], create_ret;

		ZVAL_COPY(&create_args[0], res);
		if (raidkon_stream_call_user(
			"raidkon\\unified\\polyfill\\stream\\createResource",
			&create_ret,
			1,
			create_args
		) == SUCCESS) {
			RETVAL_COPY_VALUE(&create_ret);
		} else {
			RETURN_NULL();
		}
		return;
	}

	zend_throw_exception(
		raidkon_unified_exceptions_fs_exception_ce,
		"toResource(): expected resource, NativeBackedStreamInterface, StreamInterface or DirectoryStreamInterface",
		0
	);
	RETURN_THROWS();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_stream_select, 0, 4, MAY_BE_LONG|MAY_BE_FALSE)
	ZEND_ARG_INFO(1, read)
	ZEND_ARG_INFO(1, write)
	ZEND_ARG_INFO(1, except)
	ZEND_ARG_TYPE_INFO(0, seconds, IS_LONG, 1)
	ZEND_ARG_TYPE_INFO(0, microseconds, IS_LONG, 1)
ZEND_END_ARG_INFO()

static double raidkon_stream_now_seconds(void)
{
	zval args[1], ret;

	ZVAL_TRUE(&args[0]);
	if (raidkon_stream_call_php("microtime", &ret, 1, args) == SUCCESS && Z_TYPE(ret) == IS_DOUBLE) {
		double now = Z_DVAL(ret);
		zval_ptr_dtor(&ret);
		return now;
	}
	zval_ptr_dtor(&ret);

	return 0.0;
}

PHP_FUNCTION(raidkon_unified_polyfill_stream_fclose)
{
	zval *res;
	zif_handler orig = raidkon_unified_orig_fclose;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(res)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_unified_embed_proc_pipe_fclose_user_zval(res)) {
		if (EG(exception)) {
			RETURN_THROWS();
		}
		RETURN_TRUE;
	}

	if (orig) {
		orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);

		return;
	}

	RETURN_FALSE;
}

PHP_FUNCTION(raidkon_unified_polyfill_stream_stream_select)
{
	zval *read = NULL, *write = NULL, *except = NULL;
	zend_long seconds = 0, microseconds = 0;
	double deadline = 0.0;
	bool has_deadline = 0;
	bool embed_select_guard = 0;

	if (zend_parse_parameters(
			ZEND_NUM_ARGS(),
			"a!a!a!l|l",
			&read,
			&write,
			&except,
			&seconds,
			&microseconds
		) == FAILURE) {
		RETURN_THROWS();
	}

	/* Native proc/popen pipes: delegate straight to PHP core (plain php-crypt + embed). */
	if (raidkon_stream_has_watch_streams(read, write, except)
		&& !raidkon_stream_watch_has_unified_io(read, write, except)
		&& raidkon_stream_watch_all_native(read, write, except)) {
		zif_handler orig = raidkon_unified_stream_get_orig_handler("stream_select");

		if (orig) {
			orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			return;
		}
	}

	/* Unified proc pipes backed by native ResourceStream fds: delegate to core
	 * stream_select via unified php_stream cast (no export/prune — avoids heap UAF). */
	if (raidkon_stream_has_watch_streams(read, write, except)
		&& raidkon_stream_watch_all_native_backed_unified(read, write, except)) {
		zif_handler orig = raidkon_unified_stream_get_orig_handler("stream_select");
		bool embed_guard = raidkon_stream_is_embed_host();

		if (embed_guard) {
			if (raidkon_stream_select_depth_local == 0) {
				raidkon_stream_embed_select_depth_ex(true, true);
			}
			raidkon_stream_pin_native_rs_from_watch_arrays(read, write, except);
			raidkon_unified_stream_embed_pump_stdout_stderr_relays();
		} else {
			raidkon_stream_select_depth_local++;
			raidkon_stream_pin_native_rs_from_watch_arrays(read, write, except);
		}
		if (embed_guard) {
			zval nb_ret;

			if (raidkon_stream_select_native_backed_embed(
					read, write, except, seconds, microseconds, &nb_ret
				) == SUCCESS) {
				if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0) {
					fprintf(stderr,
						"[embed] native_backed stream_select ztype=%d ret=%ld write_elems=%u defer=%d depth=%d\n",
						(int) Z_TYPE(nb_ret),
						(Z_TYPE(nb_ret) == IS_LONG ? (long) Z_LVAL(nb_ret) : -1L),
						(write && Z_TYPE_P(write) == IS_ARRAY)
							? (unsigned) zend_hash_num_elements(Z_ARRVAL_P(write)) : 0U,
						0,
						raidkon_stream_select_depth_local);
					fflush(stderr);
				}
				RETVAL_COPY_VALUE(&nb_ret);
				raidkon_stream_embed_clear_php_select_depth_for_host_calls();
				raidkon_stream_embed_select_depth(false);
				return;
			}
			zval_ptr_dtor(&nb_ret);
		}
		if (orig) {
			orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			if (Z_TYPE_P(return_value) == IS_UNDEF) {
				ZVAL_LONG(return_value, 0);
			}
			if (embed_guard) {
				raidkon_stream_embed_clear_php_select_depth_for_host_calls();
				raidkon_stream_embed_select_depth(false);
			} else if (raidkon_stream_select_depth_local > 0) {
				raidkon_stream_select_depth_decrement_raw();
			}
			return;
		}
		if (embed_guard) {
			raidkon_stream_embed_select_depth(false);
		} else if (raidkon_stream_select_depth_local > 0) {
			raidkon_stream_select_depth_decrement_raw();
		}
	}

#if 0 /* legacy export/prune path — disabled (heap corruption on embed fclose) */
	if (raidkon_stream_has_watch_streams(read, write, except)
		&& raidkon_stream_watch_all_native_backed_unified(read, write, except)) {
		zval native_read, native_write, native_exc, native_args[5], native_ret;
		zif_handler orig;
		bool embed_select_guard = raidkon_stream_is_embed_host();

		ZVAL_UNDEF(&native_read);
		ZVAL_UNDEF(&native_write);
		ZVAL_UNDEF(&native_exc);

		if (embed_select_guard) {
			raidkon_stream_embed_select_depth(true);
		}
		raidkon_stream_pin_native_rs_from_watch_arrays(read, write, except);

		if (!raidkon_stream_export_native_select_array(read, &native_read)
			|| !raidkon_stream_export_native_select_array(write, &native_write)
			|| !raidkon_stream_export_native_select_array(except, &native_exc)) {
			raidkon_stream_select_rs_pins_release();
			if (embed_select_guard) {
				raidkon_stream_embed_select_depth(false);
			}
			zval_ptr_dtor(&native_read);
			zval_ptr_dtor(&native_write);
			zval_ptr_dtor(&native_exc);
		} else {
			ZVAL_COPY(&native_args[0], &native_read);
			ZVAL_COPY(&native_args[1], &native_write);
			ZVAL_COPY(&native_args[2], &native_exc);
			ZVAL_LONG(&native_args[3], seconds);
			ZVAL_LONG(&native_args[4], microseconds);

			orig = raidkon_unified_stream_get_orig_handler("stream_select");
			if (orig
				&& raidkon_unified_stream_native_call("stream_select", native_args, 5, &native_ret) == SUCCESS
			) {
				if (read && Z_TYPE_P(read) == IS_ARRAY) {
					raidkon_stream_prune_unified_to_native_ready(read, &native_read);
				}
				if (write && Z_TYPE_P(write) == IS_ARRAY) {
					raidkon_stream_prune_unified_to_native_ready(write, &native_write);
				}
				if (except && Z_TYPE_P(except) == IS_ARRAY) {
					raidkon_stream_prune_unified_to_native_ready(except, &native_exc);
				}
				zval_ptr_dtor(&native_args[0]);
				zval_ptr_dtor(&native_args[1]);
				zval_ptr_dtor(&native_args[2]);
				raidkon_stream_release_native_select_array(&native_read);
				raidkon_stream_release_native_select_array(&native_write);
				raidkon_stream_release_native_select_array(&native_exc);
				/* Pins released on ResourceStream::close or embed reset — not here
				 * (early release invalidates rs for encoded proc_open+select+fclose). */
				if (embed_select_guard) {
					raidkon_stream_embed_select_depth(false);
				}
				RETVAL_COPY_VALUE(&native_ret);
				return;
			}
			zval_ptr_dtor(&native_ret);

			zval_ptr_dtor(&native_args[0]);
			zval_ptr_dtor(&native_args[1]);
			zval_ptr_dtor(&native_args[2]);
			raidkon_stream_release_native_select_array(&native_read);
			raidkon_stream_release_native_select_array(&native_write);
			raidkon_stream_release_native_select_array(&native_exc);
			raidkon_stream_select_rs_pins_release();
			if (embed_select_guard) {
				raidkon_stream_embed_select_depth(false);
			}
		}
	}
#endif

	if (seconds != 0 || microseconds != 0) {
		has_deadline = 1;
		deadline = raidkon_stream_now_seconds() + (double) seconds + (double) microseconds / 1000000.0;
	}

	for (;;) {
		zend_long sec = seconds;
		zend_long usec = microseconds;
		zval r, w, e, native_args[5], ret, err_before, err_after;

		if (has_deadline) {
			double remaining = deadline - raidkon_stream_now_seconds();
			if (remaining <= 0.0) {
				raidkon_stream_select_clear_array(read);
				raidkon_stream_select_clear_array(write);
				raidkon_stream_select_clear_array(except);
				if (embed_select_guard) {
					raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
				}
				RETURN_LONG(0);
			}
			sec = (zend_long) floor(remaining);
			usec = (zend_long) round((remaining - (double) sec) * 1000000.0);
			if (usec >= 1000000) {
				sec++;
				usec -= 1000000;
			}
		}

		if (read && Z_TYPE_P(read) == IS_ARRAY) {
			ZVAL_COPY(&r, read);
		} else {
			ZVAL_NULL(&r);
		}
		if (write && Z_TYPE_P(write) == IS_ARRAY) {
			ZVAL_COPY(&w, write);
		} else {
			ZVAL_NULL(&w);
		}
		if (except && Z_TYPE_P(except) == IS_ARRAY) {
			ZVAL_COPY(&e, except);
		} else {
			ZVAL_NULL(&e);
		}

		ZVAL_COPY(&native_args[0], &r);
		ZVAL_COPY(&native_args[1], &w);
		ZVAL_COPY(&native_args[2], &e);
		ZVAL_LONG(&native_args[3], sec);
		ZVAL_LONG(&native_args[4], usec);

		raidkon_stream_call_php("error_get_last", &err_before, 0, NULL);

		if (!raidkon_stream_has_watch_streams(&r, &w, &e)) {
			if (has_deadline && raidkon_stream_now_seconds() >= deadline) {
				raidkon_stream_select_clear_array(read);
				raidkon_stream_select_clear_array(write);
				raidkon_stream_select_clear_array(except);
				if (embed_select_guard) {
					raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
				}
				RETURN_LONG(0);
			}
			if (raidkon_stream_has_watch_streams(read, write, except)) {
				raidkon_stream_select_embed_blocking_wait(read, write, except, sec, usec);
				zval_ptr_dtor(&err_before);
				zval_ptr_dtor(&r);
				zval_ptr_dtor(&w);
				zval_ptr_dtor(&e);
				continue;
			}
		}

		if (raidkon_stream_use_embed_select_path(read, write, except)
			&& raidkon_stream_has_watch_streams(read, write, except)
		) {
			zend_result embed_select_result;

			if (!embed_select_guard) {
				raidkon_stream_embed_select_depth(true);
				embed_select_guard = 1;
			}
			/* Unified/embed proc pipes: poll internal pipepairs, not bridge fds. */
			embed_select_result = raidkon_stream_select_embed_unified(
				Z_TYPE(r) == IS_ARRAY ? &r : NULL,
				Z_TYPE(w) == IS_ARRAY ? &w : NULL,
				Z_TYPE(e) == IS_ARRAY ? &e : NULL,
				sec,
				usec,
				&ret
			);

			if (embed_select_result == SUCCESS) {
				if (Z_TYPE(ret) == IS_LONG && Z_LVAL(ret) > 0) {
					if (embed_select_guard) {
						bool defer_leave = (Z_TYPE(w) == IS_ARRAY
							&& zend_hash_num_elements(Z_ARRVAL(w)) > 0);
						raidkon_stream_embed_finish_embed_select_guard(
							&embed_select_guard,
							defer_leave
						);
					}
					if (read && Z_TYPE_P(read) == IS_ARRAY) {
						zval_ptr_dtor(read);
						ZVAL_COPY(read, &r);
					}
					if (write && Z_TYPE_P(write) == IS_ARRAY) {
						zval_ptr_dtor(write);
						ZVAL_COPY(write, &w);
					}
					if (except && Z_TYPE_P(except) == IS_ARRAY) {
						zval_ptr_dtor(except);
						ZVAL_COPY(except, &e);
					}
					RETVAL_LONG(Z_LVAL(ret));
					zval_ptr_dtor(&ret);
					zval_ptr_dtor(&r);
					zval_ptr_dtor(&w);
					zval_ptr_dtor(&e);
					zval_ptr_dtor(&err_before);
					return;
				}

				if (has_deadline && raidkon_stream_now_seconds() >= deadline) {
					raidkon_stream_select_clear_array(read);
					raidkon_stream_select_clear_array(write);
					raidkon_stream_select_clear_array(except);
					if (embed_select_guard) {
						raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
					}
					RETVAL_LONG(0);
					zval_ptr_dtor(&ret);
					zval_ptr_dtor(&r);
					zval_ptr_dtor(&w);
					zval_ptr_dtor(&e);
					zval_ptr_dtor(&err_before);
					return;
				}

				if (Z_TYPE(ret) == IS_LONG && Z_LVAL(ret) == 0
					&& raidkon_stream_has_watch_streams(read, write, except)) {
					raidkon_stream_select_embed_blocking_wait(read, write, except, 0, 1000);
					zval_ptr_dtor(&err_before);
					zval_ptr_dtor(&ret);
					zval_ptr_dtor(&r);
					zval_ptr_dtor(&w);
					zval_ptr_dtor(&e);
					continue;
				}

				if (read && Z_TYPE_P(read) == IS_ARRAY) {
					zval_ptr_dtor(read);
					ZVAL_COPY(read, &r);
				}
				if (write && Z_TYPE_P(write) == IS_ARRAY) {
					zval_ptr_dtor(write);
					ZVAL_COPY(write, &w);
				}
				if (except && Z_TYPE_P(except) == IS_ARRAY) {
					zval_ptr_dtor(except);
					ZVAL_COPY(except, &e);
				}
				if (embed_select_guard) {
					raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
				}
				RETVAL_LONG(Z_TYPE(ret) == IS_LONG ? Z_LVAL(ret) : 0);
				zval_ptr_dtor(&ret);
				zval_ptr_dtor(&r);
				zval_ptr_dtor(&w);
				zval_ptr_dtor(&e);
				zval_ptr_dtor(&err_before);
				return;
			}
		}

		if (!raidkon_stream_use_embed_select_path(read, write, except)
			&& !raidkon_stream_watch_has_unified_io(read, write, except)
			&& raidkon_stream_watch_all_native(read, write, except)) {
			bool native_track_depth = !embed_select_guard;

			/* Native OS fds (popen/proc): skip embed enter/leave — poisons proc_open. */
			native_track_depth = false;

			if (native_track_depth) {
				raidkon_stream_embed_select_depth(true);
			}
			if (raidkon_unified_stream_native_call("stream_select", native_args, 5, &ret) == SUCCESS
				&& Z_TYPE(ret) != IS_FALSE) {
				if (native_track_depth) {
					raidkon_stream_embed_select_depth(false);
				}
				if (read && Z_TYPE_P(read) == IS_ARRAY) {
					zval_ptr_dtor(read);
					ZVAL_COPY(read, &r);
				}
				if (write && Z_TYPE_P(write) == IS_ARRAY) {
					zval_ptr_dtor(write);
					ZVAL_COPY(write, &w);
				}
				if (except && Z_TYPE_P(except) == IS_ARRAY) {
					zval_ptr_dtor(except);
					ZVAL_COPY(except, &e);
				}
				if (Z_TYPE(ret) == IS_LONG) {
					RETVAL_LONG(Z_LVAL(ret));
				} else {
					RETVAL_LONG(0);
				}
				zval_ptr_dtor(&ret);
				zval_ptr_dtor(&r);
				zval_ptr_dtor(&w);
				zval_ptr_dtor(&e);
				zval_ptr_dtor(&err_before);
				return;
			}

			if (native_track_depth) {
				raidkon_stream_embed_select_depth(false);
			}
		}

		if (raidkon_stream_select_value_error_empty_arrays()) {
			zend_clear_exception();
		}

		raidkon_stream_call_php("error_get_last", &err_after, 0, NULL);
		if (raidkon_stream_select_interrupted(&err_before, &err_after)) {
			zval_ptr_dtor(&err_before);
			zval_ptr_dtor(&err_after);
			zval_ptr_dtor(&ret);
			zval_ptr_dtor(&r);
			zval_ptr_dtor(&w);
			zval_ptr_dtor(&e);
			continue;
		}

		if (raidkon_stream_has_watch_streams(read, write, except)
			&& (
				!raidkon_stream_has_watch_streams(&r, &w, &e)
				|| (
					raidkon_stream_select_arrays_unchanged(read, &r)
					&& raidkon_stream_select_arrays_unchanged(write, &w)
					&& raidkon_stream_select_arrays_unchanged(except, &e)
				)
			)) {
			if (has_deadline && raidkon_stream_now_seconds() >= deadline) {
				raidkon_stream_select_clear_array(read);
				raidkon_stream_select_clear_array(write);
				raidkon_stream_select_clear_array(except);
				if (embed_select_guard) {
					raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
				}
				RETURN_LONG(0);
			}
			raidkon_stream_select_embed_blocking_wait(read, write, except, 0, 1000);
			zval_ptr_dtor(&err_before);
			zval_ptr_dtor(&err_after);
			zval_ptr_dtor(&ret);
			zval_ptr_dtor(&r);
			zval_ptr_dtor(&w);
			zval_ptr_dtor(&e);
			continue;
		}

		zval_ptr_dtor(&err_before);
		zval_ptr_dtor(&err_after);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&r);
		zval_ptr_dtor(&w);
		zval_ptr_dtor(&e);
		if (raidkon_stream_use_embed_select_path(read, write, except)
			&& raidkon_stream_has_watch_streams(read, write, except)) {
			/* Unified/embed proc pipes: never false while watches remain (empty write array). */
			if (embed_select_guard) {
				raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
			}
			RETVAL_LONG(0);
			return;
		}
		if (embed_select_guard) {
			raidkon_stream_embed_finish_embed_select_guard(&embed_select_guard, false);
		}
		RETURN_FALSE;
	}
}

static void raidkon_unified_stream_register_wrapper(void)
{
	zval wrappers, args[2], ret, found;

	if (raidkon_stream_call_php("stream_get_wrappers", &wrappers, 0, NULL) != SUCCESS
		|| Z_TYPE(wrappers) != IS_ARRAY) {
		return;
	}

	ZVAL_STRING(&args[0], "raidkonunified");
	ZVAL_COPY(&args[1], &wrappers);
	ZVAL_TRUE(&args[2]);
	if (raidkon_stream_call_php("in_array", &found, 3, args) == SUCCESS && Z_TYPE(found) == IS_TRUE) {
		zval_ptr_dtor(&found);
		zval_ptr_dtor(&wrappers);
		zval_ptr_dtor(&args[0]);
		return;
	}
	zval_ptr_dtor(&found);
	zval_ptr_dtor(&args[0]);

	ZVAL_STRING(&args[0], "raidkonunified");
	ZVAL_STRING(&args[1], "raidkon\\unified\\polyfill\\stream\\StreamWrapper");
	raidkon_stream_call_php("stream_wrapper_register", &ret, 2, args);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&wrappers);
}

static const zend_function_entry raidkon_directory_proxy_methods[] = {
	PHP_ME(DirectoryProxyStream, __construct, arginfo_directory_proxy_construct, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, of, arginfo_directory_proxy_of, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(DirectoryProxyStream, getStreamType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, close, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, isClosed, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, getWrapperType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, getWrapperData, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, getUri, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, getMediaType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, readEntry, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, rewindDirectory, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(DirectoryProxyStream, eof, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry raidkon_proxy_native_methods[] = {
	PHP_ME(ProxyNativeStream, __construct, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, of, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(ProxyNativeStream, getStreamType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, close, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isClosed, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getWrapperType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getWrapperData, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getUri, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getMediaType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getMode, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, read, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, write, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, eof, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, flush, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, seek, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, tell, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getStat, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isReadable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isWritable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isSeekable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isBinary, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isTimedOut, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isBlocking, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getUnreadBytes, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isReadableForSelect, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isWritableForSelect, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isExceptForSelect, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, setBlocking, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, setReadTimeout, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, setChunkSize, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, setReadBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, setWriteBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getReadTimeoutSeconds, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getReadTimeoutMicroseconds, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getChunkSize, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getReadBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getWriteBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, supportsLock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, lock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, unlock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isTty, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, isLocal, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyNativeStream, getNativeResource, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry raidkon_resource_stream_methods[] = {
	PHP_ME(ResourceStream, __construct, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, of, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(ResourceStream, isPhpStreamHandle, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(ResourceStream, getStreamType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, close, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, exportProcOpenHandle, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isClosed, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getWrapperType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getWrapperData, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getUri, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getMediaType, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, read, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, write, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, eof, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, flush, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, seek, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, tell, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getStat, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isReadable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isWritable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isSeekable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isBinary, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getMode, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isTimedOut, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isBlocking, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getUnreadBytes, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isReadableForSelect, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isWritableForSelect, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isExceptForSelect, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, setBlocking, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, setReadTimeout, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, setChunkSize, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, setReadBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, setWriteBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getReadTimeoutSeconds, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getReadTimeoutMicroseconds, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getChunkSize, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getReadBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getWriteBuffer, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, supportsLock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, lock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, unlock, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isTty, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, isLocal, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, getNativeResource, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(ResourceStream, release, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry raidkon_stream_wrapper_methods[] = {
	PHP_ME(StreamWrapper, stream_open, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_read, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_write, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_close, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_eof, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_flush, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_seek, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_tell, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_ME(StreamWrapper, stream_stat, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry raidkon_stream_native_class_methods[] = {
	PHP_ME(Native, call, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_FE_END
};

static const zend_function_entry raidkon_polyfill_stream_functions[] = {
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		toResource,
		zif_raidkon_unified_polyfill_stream_to_resource,
		arginfo_raidkon_polyfill_toResource
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		stream_select,
		zif_raidkon_unified_polyfill_stream_stream_select,
		arginfo_raidkon_polyfill_stream_select
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		osProcPipePair,
		zif_raidkon_unified_polyfill_stream_os_proc_pipe_pair,
		arginfo_raidkon_polyfill_os_proc_pipe_pair
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		closeProcPipeFd,
		zif_raidkon_unified_polyfill_stream_close_proc_pipe_fd,
		arginfo_raidkon_polyfill_close_fd
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		embedPumpStdinRelays,
		zif_raidkon_unified_polyfill_stream_embed_pump_stdin_relays,
		arginfo_raidkon_polyfill_embed_pump_stdin_relays
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		embedMarkProcPipeRelayClosed,
		zif_raidkon_unified_polyfill_stream_embed_mark_proc_pipe_relay_closed,
		arginfo_raidkon_polyfill_embed_mark_proc_pipe_relay_closed
	)
	ZEND_NS_NAMED_FE(
		"raidkon\\unified\\polyfill\\stream",
		embedRegisterProcPipeBridgeEndpoint,
		zif_raidkon_unified_polyfill_stream_embed_register_proc_pipe_bridge_endpoint,
		arginfo_raidkon_polyfill_embed_register_proc_pipe_bridge_endpoint
	)
	ZEND_NS_NAMED_FE(		"raidkon\\unified\\polyfill\\stream",
		embedSelectDepthActive,
		zif_raidkon_unified_polyfill_stream_embed_select_depth_active,
		arginfo_raidkon_polyfill_embed_select_depth_active
	)
	ZEND_FE_END
};

void raidkon_unified_stream_polyfill_minit(void)
{
	zend_class_entry ce;

	raidkon_embed_proc_unified_registry_init();

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\polyfill\\stream\\DirectoryProxyStream", raidkon_directory_proxy_methods);
	raidkon_unified_directory_proxy_stream_ce = zend_register_internal_class(&ce);
	raidkon_unified_directory_proxy_stream_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_class_implements(
		raidkon_unified_directory_proxy_stream_ce,
		1,
		raidkon_unified_polyfill_directory_stream_interface_ce
	);
	memcpy(&raidkon_directory_proxy_handlers, zend_get_std_object_handlers(), sizeof(zend_object_handlers));
	raidkon_directory_proxy_handlers.offset = XtOffsetOf(raidkon_directory_proxy_object, std);
	raidkon_directory_proxy_handlers.free_obj = raidkon_directory_proxy_free_obj;
	raidkon_directory_proxy_handlers.clone_obj = NULL;
	raidkon_unified_directory_proxy_stream_ce->create_object = raidkon_directory_proxy_create_obj;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\polyfill\\stream\\ProxyNativeStream", raidkon_proxy_native_methods);
	raidkon_unified_proxy_native_stream_ce = zend_register_internal_class(&ce);
	raidkon_unified_proxy_native_stream_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_class_implements(raidkon_unified_proxy_native_stream_ce, 2,
		raidkon_unified_polyfill_stream_interface_ce,
		raidkon_unified_polyfill_native_backed_stream_interface_ce
	);
	memcpy(&raidkon_proxy_native_handlers, zend_get_std_object_handlers(), sizeof(zend_object_handlers));
	raidkon_proxy_native_handlers.offset = XtOffsetOf(raidkon_proxy_native_object, std);
	raidkon_proxy_native_handlers.free_obj = raidkon_proxy_native_free_obj;
	raidkon_proxy_native_handlers.clone_obj = NULL;
	raidkon_unified_proxy_native_stream_ce->create_object = raidkon_proxy_native_create_obj;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\polyfill\\stream\\ResourceStream", raidkon_resource_stream_methods);
	raidkon_unified_resource_stream_ce = zend_register_internal_class(&ce);
	raidkon_unified_resource_stream_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_class_implements(raidkon_unified_resource_stream_ce, 2,
		raidkon_unified_polyfill_stream_interface_ce,
		raidkon_unified_polyfill_native_backed_stream_interface_ce
	);
	memcpy(&raidkon_resource_stream_handlers, zend_get_std_object_handlers(), sizeof(zend_object_handlers));
	raidkon_resource_stream_handlers.offset = XtOffsetOf(raidkon_resource_stream_object, std);
	raidkon_resource_stream_handlers.free_obj = raidkon_resource_stream_free_obj;
	raidkon_resource_stream_handlers.clone_obj = NULL;
	raidkon_unified_resource_stream_ce->create_object = raidkon_resource_stream_create_obj;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\polyfill\\stream\\StreamWrapper", raidkon_stream_wrapper_methods);
	raidkon_unified_stream_wrapper_ce = zend_register_internal_class(&ce);
	raidkon_unified_stream_wrapper_ce->ce_flags |= ZEND_ACC_FINAL;
	memcpy(&raidkon_stream_wrapper_handlers, zend_get_std_object_handlers(), sizeof(zend_object_handlers));
	raidkon_stream_wrapper_handlers.offset = XtOffsetOf(raidkon_stream_wrapper_object, std);
	raidkon_stream_wrapper_handlers.free_obj = raidkon_stream_wrapper_free_obj;
	raidkon_stream_wrapper_handlers.clone_obj = NULL;
	raidkon_unified_stream_wrapper_ce->create_object = raidkon_stream_wrapper_create_obj;
	zend_declare_property_null(
		raidkon_unified_stream_wrapper_ce,
		"context",
		sizeof("context") - 1,
		ZEND_ACC_PUBLIC
	);

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\polyfill\\stream\\Native", raidkon_stream_native_class_methods);
	raidkon_unified_stream_native_class_ce = zend_register_internal_class(&ce);
	raidkon_unified_stream_native_class_ce->ce_flags |= ZEND_ACC_FINAL;

	zend_register_functions(NULL, raidkon_polyfill_stream_functions, NULL, MODULE_PERSISTENT);
	raidkon_unified_stream_register_wrapper();
}

void raidkon_unified_stream_polyfill_mshutdown(void)
{
	raidkon_embed_proc_unified_registry_shutdown();
	raidkon_embed_proc_relay_closed_fds_shutdown();
}


