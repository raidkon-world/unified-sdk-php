#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "Zend/zend_enum.h"
#include "main/php_streams.h"
#include "stream_classes.h"
#include "stream_interfaces.h"
#include "stream_enums.h"
#include "stream_internal.h"
#include "stream_ops.h"
#include "../spl/exceptions.h"

#include <string.h>
#include <errno.h>
#include <poll.h>
#include <sys/file.h>

#if defined(__GNUC__)
extern void rcg_embed_stream_select_enter(void) __attribute__((weak));
extern void rcg_embed_stream_select_leave(void) __attribute__((weak));
extern void rcg_embed_stream_select_force_reset(void) __attribute__((weak));
#endif

static bool raidkon_stream_watch_has_unified_io(zval *read, zval *write, zval *except);
static bool raidkon_stream_watch_all_native(zval *read, zval *write, zval *except);
static bool raidkon_stream_has_watch_streams(zval *read, zval *write, zval *except);

zend_class_entry *raidkon_unified_resource_stream_ce;
zend_class_entry *raidkon_unified_proxy_native_stream_ce;
zend_class_entry *raidkon_unified_directory_proxy_stream_ce;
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

static bool raidkon_stream_select_depth_active(void)
{
	return raidkon_stream_select_depth_local > 0;
}

static void raidkon_stream_embed_select_depth(bool enter)
{
	if (enter) {
		if (raidkon_stream_select_depth_local == 0) {
			raidkon_stream_embed_reset_deferred_proc_cache();
			static zend_class_entry *embed_executer_ce = NULL;
			zend_function *fn;
			zval ret;

			if (!embed_executer_ce) {
				embed_executer_ce = raidkon_stream_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
			}
			if (embed_executer_ce) {
				fn = zend_hash_str_find_ptr(
					&embed_executer_ce->function_table,
					"enterStreamSelect",
					sizeof("enterStreamSelect") - 1
				);
				if (fn) {
					zend_call_known_function(fn, NULL, embed_executer_ce, &ret, 0, NULL, NULL);
					zval_ptr_dtor(&ret);
				}
			}
		}
		raidkon_stream_select_depth_local++;
		return;
	}

	if (raidkon_stream_select_depth_local > 0) {
		raidkon_stream_select_depth_local--;
	}
	if (raidkon_stream_select_depth_local == 0) {
		raidkon_stream_embed_reset_deferred_proc_cache();
		static zend_class_entry *embed_executer_ce = NULL;
		zend_function *fn;
		zval ret;

		if (!embed_executer_ce) {
			embed_executer_ce = raidkon_stream_lookup_class("zetep\\codeguard_binary\\EmbedExecuter");
		}
		if (embed_executer_ce) {
			fn = zend_hash_str_find_ptr(
				&embed_executer_ce->function_table,
				"leaveStreamSelect",
				sizeof("leaveStreamSelect") - 1
			);
			if (fn) {
				zend_call_known_function(fn, NULL, embed_executer_ce, &ret, 0, NULL, NULL);
				zval_ptr_dtor(&ret);
			}
		}
	}
}

static bool raidkon_stream_is_embed_host(void)
{
	const char *embed = getenv("EMBED_UFSR_PATH");

	return embed && embed[0] != '\0';
}

static bool raidkon_stream_write_watch_empty(zval *write)
{
	return !write || Z_TYPE_P(write) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL_P(write)) == 0;
}

static bool raidkon_stream_use_embed_select_path(zval *read, zval *write, zval *except)
{
	if (!raidkon_stream_has_watch_streams(read, write, except)) {
		return false;
	}

	if (raidkon_stream_watch_has_unified_io(read, write, except)) {
		return true;
	}

	/* Embed host: unified proc pipes and bridge fds — but not native OS popen/proc pipes. */
	if (raidkon_stream_is_embed_host()
		&& !raidkon_stream_watch_all_native(read, write, except)) {
		return true;
	}

	/* PHP core stream_select(false) when write=[] but read/except watch (ProcOpen after GO). */
	if (raidkon_stream_write_watch_empty(write)
		&& (
			(read && Z_TYPE_P(read) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(read)) > 0)
			|| (except && Z_TYPE_P(except) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL_P(except)) > 0)
		)) {
		/* Native OS popen/proc pipes: always delegate to PHP core (embed + plain php-crypt). */
		if (raidkon_stream_watch_all_native(read, write, except)) {
			return false;
		}

		/* Workaround only for embed/unified proc pipes — not plain php-crypt proc_open. */
		if (raidkon_stream_is_embed_host() || raidkon_stream_watch_has_unified_io(read, write, except)) {
			return true;
		}

		return false;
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
	raidkon_stream_embed_reset_deferred_proc_cache();
#if defined(__GNUC__)
	if (rcg_embed_stream_select_force_reset) {
		rcg_embed_stream_select_force_reset();
	}
#endif
}

static bool raidkon_stream_embed_has_deferred_proc(void)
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
		RETURN_LONG(written);
	}
	zval_ptr_dtor(&ret);
	RETURN_LONG(0);
}

RAIDKON_PROXY_NATIVE_CORE_FORWARD(eof)
RAIDKON_PROXY_NATIVE_CORE_FORWARD(seek)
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

	if (polyfill) {
		bool should_close;

		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_native_call_core(intern, "shouldCloseHandlerWhenResourceCloses", &ret, 0, &arg1, &arg2);
		should_close = Z_TYPE(ret) == IS_TRUE;
		zval_ptr_dtor(&ret);
		RETURN_BOOL(should_close);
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
	zend_class_entry *native_iface = raidkon_unified_polyfill_native_backed_stream_interface_ce;
	zval create_args[1], create_ret;

	if (native_iface && instanceof_function(Z_OBJCE(intern->stream), native_iface)) {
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

static void raidkon_resource_stream_free_obj(zend_object *object)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(object);

	if (intern->closed) {
		if (Z_TYPE(intern->rs) != IS_UNDEF) {
			ZVAL_UNDEF(&intern->rs);
		}
		if (Z_TYPE(intern->unified_resource) != IS_UNDEF) {
			ZVAL_UNDEF(&intern->unified_resource);
		}
	} else {
		zval_ptr_dtor(&intern->rs);
		zval_ptr_dtor(&intern->unified_resource);
	}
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
	intern->read_timeout_seconds = 0;
	intern->read_timeout_microseconds = 0;
	intern->chunk_size = 0;
	intern->read_buffer = 0;
	intern->write_buffer = 0;

	return &intern->std;
}

static bool raidkon_resource_stream_is_closed(raidkon_resource_stream_object *intern)
{
	return intern->closed;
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
	zval args[1], ret;

	if (intern->closed) {
		return;
	}

	if (Z_TYPE(intern->unified_resource) == IS_RESOURCE) {
		ZVAL_COPY(&args[0], &intern->unified_resource);
		raidkon_stream_call_php("fclose", &ret, 1, args);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&intern->unified_resource);
		ZVAL_UNDEF(&intern->unified_resource);
		intern->closed = 1;
		if (Z_TYPE(intern->rs) != IS_UNDEF) {
			ZVAL_UNDEF(&intern->rs);
		}
		return;
	}

	ZVAL_COPY(&args[0], &intern->rs);
	raidkon_stream_call_php("fclose", &ret, 1, args);
	zval_ptr_dtor(&ret);
	intern->closed = 1;
	if (Z_TYPE(intern->rs) != IS_UNDEF) {
		ZVAL_UNDEF(&intern->rs);
	}
}

static PHP_METHOD(ResourceStream, isClosed)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(raidkon_resource_stream_is_closed(intern));
}

static PHP_METHOD(ResourceStream, shouldCloseHandlerWhenResourceCloses)
{
	RETURN_TRUE;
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

	if (!raidkon_resource_stream_is_closed(intern)) {
		ZVAL_COPY(&args[0], &intern->rs);
		raidkon_stream_call_php("fflush", &ret, 1, args);
		zval_ptr_dtor(&ret);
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
	zval read_arr, write_arr, except_arr, args[5], ret, eof_ret;
	zend_long unread = 0;
	zval meta;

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

	ZVAL_COPY(&args[0], &intern->rs);
	if (raidkon_stream_call_php("feof", &eof_ret, 1, args) == SUCCESS && Z_TYPE(eof_ret) == IS_TRUE) {
		RETURN_FALSE;
	}
	zval_ptr_dtor(&eof_ret);

	array_init(&read_arr);
	add_next_index_zval(&read_arr, &intern->rs);
	ZVAL_NULL(&write_arr);
	ZVAL_NULL(&except_arr);
	ZVAL_NULL(&args[0]);
	ZVAL_NULL(&args[1]);
	ZVAL_COPY(&args[2], &read_arr);
	ZVAL_COPY(&args[3], &write_arr);
	ZVAL_COPY(&args[4], &except_arr);

	if (raidkon_stream_call_php("stream_select", &ret, 5, args) == SUCCESS
		&& Z_TYPE(ret) == IS_LONG
		&& Z_LVAL(ret) > 0) {
		RETURN_TRUE;
	}
	zval_ptr_dtor(&ret);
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
	zval of_args[1], of_ret, create_args[1], create_ret;
	zend_function *of_fn;

	if (raidkon_resource_stream_is_closed(intern)) {
		RETURN_NULL();
	}

	if (Z_TYPE(intern->unified_resource) == IS_RESOURCE) {
		RETURN_ZVAL(&intern->unified_resource, 1, 0);
	}

	of_fn = zend_hash_str_find_ptr(
		&raidkon_unified_proxy_native_stream_ce->function_table,
		"of",
		sizeof("of") - 1
	);
	if (!of_fn) {
		RETURN_NULL();
	}

	ZVAL_OBJ(&of_args[0], Z_OBJ_P(getThis()));
	zend_call_known_function(of_fn, NULL, raidkon_unified_proxy_native_stream_ce, &of_ret, 1, of_args, NULL);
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
		ZVAL_COPY(&intern->unified_resource, &create_ret);
		RETVAL_COPY_VALUE(&create_ret);
	} else {
		RETURN_NULL();
	}
	zval_ptr_dtor(&of_ret);
}

static PHP_METHOD(ResourceStream, release)
{
	raidkon_resource_stream_object *intern = raidkon_resource_stream_from_obj(Z_OBJ_P(getThis()));

	if (intern->closed) {
		return;
	}
	if (Z_TYPE(intern->unified_resource) != IS_UNDEF) {
		ZVAL_UNDEF(&intern->unified_resource);
	}
	if (Z_TYPE(intern->rs) != IS_UNDEF) {
		ZVAL_UNDEF(&intern->rs);
	}
	intern->closed = 1;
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

static void raidkon_stream_select_retry_delay(void)
{
	zval usleep_args[1], usleep_ret;

	ZVAL_LONG(&usleep_args[0], 1000);
	raidkon_stream_call_php("usleep", &usleep_ret, 1, usleep_args);
	zval_ptr_dtor(&usleep_ret);
}

static php_stream *raidkon_stream_from_zval(zval *zv)
{
	php_stream *stream = NULL;

	if (Z_TYPE_P(zv) != IS_RESOURCE) {
		return NULL;
	}

	php_stream_from_zval_no_verify(stream, zv);

	return stream;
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
		php_stream *stream = raidkon_stream_from_zval(zv);

		if (!stream) {
			if (Z_TYPE_P(zv) == IS_RESOURCE) {
				has_stream = 1;
				continue;
			}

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
	if (raidkon_stream_embed_has_deferred_proc()) {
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
	bool watch_except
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
			if (raidkon_stream_select_depth_active() && raidkon_stream_is_embed_host()) {
				/* CGO-free: no sync_poll / flush during embed stream_select. */
				if (watch_write) {
					is_ready = 1;
				} else if (watch_read) {
					is_ready = raidkon_unified_stream_check_select_ready(stream, 1, 0, 0);
				} else {
					is_ready = 0;
				}
			} else {
				if (!raidkon_stream_select_depth_active()) {
					raidkon_unified_stream_sync_poll_pipe(stream, watch_write);
				}
				is_ready = raidkon_unified_stream_check_select_ready(stream, watch_read, watch_write, watch_except);
			}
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
		zend_hash_clean(Z_ARRVAL_P(arr));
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

	ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0);
	ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0);
	ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1);

	if (ready_count > 0) {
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
	nfds += raidkon_stream_select_collect_poll(read, 1, 0, 0, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_poll(write, 0, 1, 0, pfds + nfds, watches + nfds, 96 - nfds);
	nfds += raidkon_stream_select_collect_poll(except, 0, 0, 1, pfds + nfds, watches + nfds, 96 - nfds);

	if (nfds == 0) {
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

	ready_count = raidkon_stream_select_filter_ready(read, 1, 0, 0);
	ready_count += raidkon_stream_select_filter_ready(write, 0, 1, 0);
	ready_count += raidkon_stream_select_filter_ready(except, 0, 0, 1);

	ZVAL_LONG(return_value, ready_count);
	return SUCCESS;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_polyfill_toResource, 0, 1, MAY_BE_RESOURCE)
	ZEND_ARG_INFO(0, res)
ZEND_END_ARG_INFO()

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
		) == SUCCESS) {
			RETVAL_COPY_VALUE(&create_ret);
		} else {
			RETURN_NULL();
		}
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

	/* Plain php-crypt / native proc_open pipes: delegate straight to PHP core. */
	if (!raidkon_stream_is_embed_host()
		&& raidkon_stream_has_watch_streams(read, write, except)
		&& raidkon_stream_watch_all_native(read, write, except)) {
		zif_handler orig = raidkon_unified_stream_get_orig_handler("stream_select");

		if (orig) {
			orig(INTERNAL_FUNCTION_PARAM_PASSTHRU);
			return;
		}
	}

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
				if (read && Z_TYPE_P(read) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(read));
				}
				if (write && Z_TYPE_P(write) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(write));
				}
				if (except && Z_TYPE_P(except) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(except));
				}
				if (embed_select_guard) {
					raidkon_stream_embed_select_depth(false);
					embed_select_guard = 0;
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
				if (read && Z_TYPE_P(read) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(read));
				}
				if (write && Z_TYPE_P(write) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(write));
				}
				if (except && Z_TYPE_P(except) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(except));
				}
				if (embed_select_guard) {
					raidkon_stream_embed_select_depth(false);
					embed_select_guard = 0;
				}
				RETURN_LONG(0);
			}
			if (raidkon_stream_has_watch_streams(read, write, except)) {
				raidkon_stream_select_retry_delay();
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
			zend_long ready_count;

			if (!embed_select_guard) {
				raidkon_stream_embed_select_depth(true);
				embed_select_guard = 1;
			}
			/* Embed proc pipes: filter_ready only — avoid poll() on bridge fds (P10 SIGSEGV). */
			ready_count = raidkon_stream_select_filter_ready(
				Z_TYPE(r) == IS_ARRAY ? &r : NULL, 1, 0, 0);
			ready_count += raidkon_stream_select_filter_ready(
				Z_TYPE(w) == IS_ARRAY ? &w : NULL, 0, 1, 0);
			ready_count += raidkon_stream_select_filter_ready(
				Z_TYPE(e) == IS_ARRAY ? &e : NULL, 0, 0, 1);
			ZVAL_LONG(&ret, ready_count);
			embed_select_result = SUCCESS;

			if (embed_select_result == SUCCESS) {
				if (Z_TYPE(ret) == IS_LONG && Z_LVAL(ret) > 0) {
					if (embed_select_guard) {
						raidkon_stream_embed_select_depth(false);
						embed_select_guard = 0;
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
					if (read && Z_TYPE_P(read) == IS_ARRAY) {
						zend_hash_clean(Z_ARRVAL_P(read));
					}
					if (write && Z_TYPE_P(write) == IS_ARRAY) {
						zend_hash_clean(Z_ARRVAL_P(write));
					}
					if (except && Z_TYPE_P(except) == IS_ARRAY) {
						zend_hash_clean(Z_ARRVAL_P(except));
					}
					if (embed_select_guard) {
						raidkon_stream_embed_select_depth(false);
						embed_select_guard = 0;
					}
					RETVAL_LONG(0);
					zval_ptr_dtor(&ret);
					zval_ptr_dtor(&r);
					zval_ptr_dtor(&w);
					zval_ptr_dtor(&e);
					zval_ptr_dtor(&err_before);
					return;
				}

				if (has_deadline) {
					double remaining = deadline - raidkon_stream_now_seconds();
					if (remaining > 0.0) {
						zval usleep_args[1], usleep_ret;
						zend_long sleep_us = (zend_long) round(remaining * 1000000.0);
						if (sleep_us > 0) {
							ZVAL_LONG(&usleep_args[0], sleep_us);
							raidkon_stream_call_php("usleep", &usleep_ret, 1, usleep_args);
							zval_ptr_dtor(&usleep_ret);
						}
					}
					zval_ptr_dtor(&r);
					zval_ptr_dtor(&w);
					zval_ptr_dtor(&e);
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
					ready_count = raidkon_stream_select_filter_ready(
						Z_TYPE(r) == IS_ARRAY ? &r : NULL, 1, 0, 0);
					ready_count += raidkon_stream_select_filter_ready(
						Z_TYPE(w) == IS_ARRAY ? &w : NULL, 0, 1, 0);
					ready_count += raidkon_stream_select_filter_ready(
						Z_TYPE(e) == IS_ARRAY ? &e : NULL, 0, 0, 1);
					ZVAL_LONG(&ret, ready_count);
					if (Z_TYPE(ret) == IS_LONG && Z_LVAL(ret) > 0) {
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
							raidkon_stream_embed_select_depth(false);
							embed_select_guard = 0;
						}
						RETVAL_LONG(Z_LVAL(ret));
						zval_ptr_dtor(&ret);
						zval_ptr_dtor(&r);
						zval_ptr_dtor(&w);
						zval_ptr_dtor(&e);
						zval_ptr_dtor(&err_before);
						return;
					}
					if (read && Z_TYPE_P(read) == IS_ARRAY) {
						zend_hash_clean(Z_ARRVAL_P(read));
					}
					if (write && Z_TYPE_P(write) == IS_ARRAY) {
						zend_hash_clean(Z_ARRVAL_P(write));
					}
					if (except && Z_TYPE_P(except) == IS_ARRAY) {
						zend_hash_clean(Z_ARRVAL_P(except));
					}
					if (embed_select_guard) {
						raidkon_stream_embed_select_depth(false);
						embed_select_guard = 0;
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
					raidkon_stream_select_retry_delay();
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
					raidkon_stream_embed_select_depth(false);
					embed_select_guard = 0;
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

		if (!raidkon_stream_use_embed_select_path(read, write, except)) {
			bool native_track_depth = !embed_select_guard;

			/* Native OS fds (popen/proc): skip embed enter/leave — poisons proc_open. */
			if (raidkon_stream_watch_all_native(read, write, except)) {
				native_track_depth = false;
			}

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
				if (read && Z_TYPE_P(read) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(read));
				}
				if (write && Z_TYPE_P(write) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(write));
				}
				if (except && Z_TYPE_P(except) == IS_ARRAY) {
					zend_hash_clean(Z_ARRVAL_P(except));
				}
				if (embed_select_guard) {
					raidkon_stream_embed_select_depth(false);
					embed_select_guard = 0;
				}
				RETURN_LONG(0);
			}
			raidkon_stream_select_retry_delay();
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
				raidkon_stream_embed_select_depth(false);
				embed_select_guard = 0;
			}
			RETVAL_LONG(0);
			return;
		}
		if (embed_select_guard) {
			raidkon_stream_embed_select_depth(false);
			embed_select_guard = 0;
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
	ZEND_FE_END
};

void raidkon_unified_stream_polyfill_minit(void)
{
	zend_class_entry ce;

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
}


