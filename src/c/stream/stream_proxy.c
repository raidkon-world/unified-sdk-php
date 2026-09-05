#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_closures.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_interfaces.h"
#include "stream_classes.h"
#include "stream_interfaces.h"
#include "stream_enums.h"
#include "stream_ops.h"
#include "../spl/exceptions.h"

#include <string.h>

zend_class_entry *raidkon_unified_proxy_stream_ce;
zend_class_entry *raidkon_unified_socket_proxy_stream_ce;

typedef struct {
	zval rs;
	zval on_write;
	zval on_read;
	zval on_close;
	bool closed;
	zend_object std;
} raidkon_proxy_stream_object;

static zend_object_handlers raidkon_proxy_stream_handlers;

static inline raidkon_proxy_stream_object *raidkon_proxy_stream_from_obj(zend_object *obj)
{
	return (raidkon_proxy_stream_object *)((char *)obj - XtOffsetOf(raidkon_proxy_stream_object, std));
}

static bool raidkon_proxy_inner_is_embed_os_proc_pipe(raidkon_proxy_stream_object *intern)
{
	if (!intern || Z_TYPE(intern->rs) != IS_OBJECT) {
		return 0;
	}

	return raidkon_unified_stream_handler_is_embed_os_proc_pipe_object(Z_OBJ(intern->rs));
}

static void raidkon_proxy_maybe_pump_embed_stdin_relays(raidkon_proxy_stream_object *intern)
{
	if (!raidkon_proxy_inner_is_embed_os_proc_pipe(intern)) {
		return;
	}

	raidkon_unified_stream_embed_pump_stdin_relays();
}

static void raidkon_proxy_stream_free_obj(zend_object *object)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(object);

	zval_ptr_dtor(&intern->rs);
	zval_ptr_dtor(&intern->on_write);
	zval_ptr_dtor(&intern->on_read);
	zval_ptr_dtor(&intern->on_close);
	zend_object_std_dtor(object);
}

static zend_object *raidkon_proxy_stream_create_obj(zend_class_entry *ce)
{
	raidkon_proxy_stream_object *intern = zend_object_alloc(sizeof(raidkon_proxy_stream_object), ce);

	zend_object_std_init(&intern->std, ce);
	object_properties_init(&intern->std, ce);
	intern->std.handlers = &raidkon_proxy_stream_handlers;
	ZVAL_UNDEF(&intern->rs);
	ZVAL_UNDEF(&intern->on_write);
	ZVAL_UNDEF(&intern->on_read);
	ZVAL_UNDEF(&intern->on_close);
	intern->closed = 0;

	return &intern->std;
}

static bool raidkon_proxy_is_closed(raidkon_proxy_stream_object *intern)
{
	zval ret, arg1, arg2;

	if (intern->closed) {
		return 1;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		Z_OBJ(intern->rs),
		Z_OBJCE(intern->rs),
		NULL,
		"isClosed",
		sizeof("isClosed") - 1,
		&ret,
		0,
		&arg1,
		&arg2
	);
	if (Z_TYPE(ret) == IS_TRUE) {
		zval_ptr_dtor(&ret);
		return 1;
	}
	zval_ptr_dtor(&ret);

	return 0;
}

static void raidkon_proxy_call_rs(
	raidkon_proxy_stream_object *intern,
	const char *method,
	zval *ret,
	uint32_t argc,
	zval *arg1,
	zval *arg2
)
{
	zend_call_method(
		Z_OBJ(intern->rs),
		Z_OBJCE(intern->rs),
		NULL,
		method,
		strlen(method),
		ret,
		argc,
		argc > 0 ? arg1 : NULL,
		argc > 1 ? arg2 : NULL
	);
}

static bool raidkon_proxy_make_method_closure_callable(zend_object *obj, const char *method, zval *callable)
{
	zend_function *fn;
	zval this_zv;

	fn = zend_hash_str_find_ptr(
		&obj->ce->function_table,
		method,
		strlen(method)
	);
	if (!fn) {
		return 0;
	}

	ZVAL_OBJ_COPY(&this_zv, obj);
	zend_create_fake_closure(callable, fn, obj->ce, obj->ce, &this_zv);
	zval_ptr_dtor(&this_zv);

	return Z_TYPE_P(callable) == IS_OBJECT;
}

static void raidkon_proxy_make_method_callable(zend_object *obj, const char *method, zval *callable)
{
	if (raidkon_proxy_make_method_closure_callable(obj, method, callable)) {
		return;
	}

	array_init(callable);
	{
		zval obj_zv;
		ZVAL_OBJ_COPY(&obj_zv, obj);
		add_index_zval(callable, 0, &obj_zv);
	}
	add_index_string(callable, 1, method);
}

static zend_long raidkon_proxy_read_inner(raidkon_proxy_stream_object *intern, zend_long length)
{
	zval ret, arg1, arg2, chunk_ret;
	zend_string *result = NULL;

	if (intern->closed || raidkon_proxy_is_closed(intern)) {
		return 0;
	}

	if (length <= 0) {
		while (1) {
			zval eof_ret;

			ZVAL_UNDEF(&arg1);
			ZVAL_UNDEF(&arg2);
			raidkon_proxy_call_rs(intern, "eof", &eof_ret, 0, &arg1, &arg2);
			if (Z_TYPE(eof_ret) == IS_TRUE) {
				zval_ptr_dtor(&eof_ret);
				break;
			}
			zval_ptr_dtor(&eof_ret);

			ZVAL_LONG(&arg1, 8192);
			ZVAL_UNDEF(&arg2);
			raidkon_proxy_call_rs(intern, "read", &chunk_ret, 1, &arg1, &arg2);
			if (Z_TYPE(chunk_ret) != IS_STRING || Z_STRLEN(chunk_ret) == 0) {
				zval_ptr_dtor(&chunk_ret);
				break;
			}
			if (!result) {
				result = zend_string_copy(Z_STR(chunk_ret));
			} else {
				zend_string *merged = zend_string_alloc(ZSTR_LEN(result) + Z_STRLEN(chunk_ret), 0);
				memcpy(ZSTR_VAL(merged), ZSTR_VAL(result), ZSTR_LEN(result));
				memcpy(ZSTR_VAL(merged) + ZSTR_LEN(result), Z_STRVAL(chunk_ret), Z_STRLEN(chunk_ret));
				ZSTR_VAL(merged)[ZSTR_LEN(merged)] = '\0';
				zend_string_release(result);
				result = merged;
			}
			zval_ptr_dtor(&chunk_ret);
		}

		if (!result) {
			return 0;
		}

		zend_string_release(result);
		return 1;
	}

	ZVAL_LONG(&arg1, length);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "read", &ret, 1, &arg1, &arg2);

	return Z_TYPE(ret) == IS_STRING ? 1 : 0;
}

static zend_string *raidkon_proxy_read_inner_string(raidkon_proxy_stream_object *intern, zend_long length)
{
	zval ret, arg1, arg2, chunk_ret;
	zend_string *result = NULL;

	if (intern->closed || raidkon_proxy_is_closed(intern)) {
		return zend_string_init("", 0, 0);
	}

	if (length <= 0) {
		while (1) {
			zval eof_ret;

			ZVAL_UNDEF(&arg1);
			ZVAL_UNDEF(&arg2);
			raidkon_proxy_call_rs(intern, "eof", &eof_ret, 0, &arg1, &arg2);
			if (Z_TYPE(eof_ret) == IS_TRUE) {
				zval_ptr_dtor(&eof_ret);
				break;
			}
			zval_ptr_dtor(&eof_ret);

			ZVAL_LONG(&arg1, 8192);
			ZVAL_UNDEF(&arg2);
			raidkon_proxy_call_rs(intern, "read", &chunk_ret, 1, &arg1, &arg2);
			if (Z_TYPE(chunk_ret) != IS_STRING || Z_STRLEN(chunk_ret) == 0) {
				zval_ptr_dtor(&chunk_ret);
				break;
			}
			if (!result) {
				result = zend_string_copy(Z_STR(chunk_ret));
			} else {
				zend_string *merged = zend_string_alloc(ZSTR_LEN(result) + Z_STRLEN(chunk_ret), 0);
				memcpy(ZSTR_VAL(merged), ZSTR_VAL(result), ZSTR_LEN(result));
				memcpy(ZSTR_VAL(merged) + ZSTR_LEN(result), Z_STRVAL(chunk_ret), Z_STRLEN(chunk_ret));
				ZSTR_VAL(merged)[ZSTR_LEN(merged)] = '\0';
				zend_string_release(result);
				result = merged;
			}
			zval_ptr_dtor(&chunk_ret);
		}

		return result ? result : zend_string_init("", 0, 0);
	}

	ZVAL_LONG(&arg1, length);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "read", &ret, 1, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_STRING) {
		return zend_string_copy(Z_STR(ret));
	}
	zval_ptr_dtor(&ret);

	return zend_string_init("", 0, 0);
}

static zend_long raidkon_proxy_write_inner(raidkon_proxy_stream_object *intern, zend_string *data)
{
	zval ret, arg1, arg2;

	if (intern->closed || raidkon_proxy_is_closed(intern)) {
		return 0;
	}

	ZVAL_STR(&arg1, data);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "write", &ret, 1, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		zend_long written = Z_LVAL(ret);
		zval_ptr_dtor(&ret);
		if (written > 0) {
			raidkon_proxy_maybe_pump_embed_stdin_relays(intern);
		}
		return written;
	}
	zval_ptr_dtor(&ret);

	return 0;
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_proxy_stream_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, rs, raidkon\\unified\\stream\\interfaces\\StreamInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_proxy_stream_createWrite, 0, 2, raidkon\\unified\\stream\\interfaces\\StreamInterface, 0)
	ZEND_ARG_OBJ_INFO(0, rs, raidkon\\unified\\stream\\interfaces\\StreamInterface, 0)
	ZEND_ARG_INFO(0, callBack)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_proxy_stream_createRead, 0, 2, raidkon\\unified\\stream\\interfaces\\StreamInterface, 0)
	ZEND_ARG_OBJ_INFO(0, rs, raidkon\\unified\\stream\\interfaces\\StreamInterface, 0)
	ZEND_ARG_INFO(0, callBack)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_proxy_stream_of, 0, 1, raidkon\\unified\\stream\\ProxyStream, 0)
	ZEND_ARG_OBJ_INFO(0, res, raidkon\\unified\\stream\\interfaces\\StreamInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_proxy_overrideOnWrite, 0, 0, 1)
	ZEND_ARG_INFO(0, callBack)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_proxy_overrideOnRead, 0, 0, 1)
	ZEND_ARG_INFO(0, callBack)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_proxy_overrideOnClose, 0, 0, 1)
	ZEND_ARG_INFO(0, callBack)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_void, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_bool, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_proxy_getUri, 0, 0, MAY_BE_STRING|MAY_BE_NULL)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_getMode, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_read, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, length, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_write, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_seek, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, whence, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_proxy_getStat, 0, 0, MAY_BE_OBJECT|MAY_BE_NULL)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_setBlocking, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, blocking, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_setReadTimeout, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, seconds, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, microseconds, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_setChunkSize, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_setReadBuffer, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_setWriteBuffer, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_proxy_lock, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, operation, raidkon\\unified\\stream\\enums\\LockOperation, 0)
ZEND_END_ARG_INFO()

static PHP_METHOD(ProxyStream, __construct)
{
	zval *rs;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(rs, raidkon_unified_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->rs, rs);
}

static PHP_METHOD(ProxyStream, createWrite)
{
	zval *rs, *callback, proxy_zv;
	zend_object *proxy;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(rs, raidkon_unified_stream_interface_ce)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&proxy_zv, raidkon_unified_proxy_stream_ce);
	proxy = Z_OBJ(proxy_zv);
	ZVAL_OBJ_COPY(&raidkon_proxy_stream_from_obj(proxy)->rs, Z_OBJ_P(rs));
	ZVAL_COPY(&raidkon_proxy_stream_from_obj(proxy)->on_write, callback);
	RETURN_OBJ(proxy);
}

static PHP_METHOD(ProxyStream, createRead)
{
	zval *rs, *callback, proxy_zv;
	zend_object *proxy;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_OBJECT_OF_CLASS(rs, raidkon_unified_stream_interface_ce)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&proxy_zv, raidkon_unified_proxy_stream_ce);
	proxy = Z_OBJ(proxy_zv);
	ZVAL_OBJ_COPY(&raidkon_proxy_stream_from_obj(proxy)->rs, Z_OBJ_P(rs));
	ZVAL_COPY(&raidkon_proxy_stream_from_obj(proxy)->on_read, callback);
	RETURN_OBJ(proxy);
}

static PHP_METHOD(ProxyStream, of)
{
	zval *rs, proxy_zv;
	zend_object *proxy;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(rs, raidkon_unified_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&proxy_zv, raidkon_unified_proxy_stream_ce);
	proxy = Z_OBJ(proxy_zv);
	ZVAL_OBJ_COPY(&raidkon_proxy_stream_from_obj(proxy)->rs, Z_OBJ_P(rs));
	RETURN_OBJ(proxy);
}

static PHP_METHOD(ProxyStream, overrideOnWrite)
{
	zval *callback;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->on_write, callback);
}

static PHP_METHOD(ProxyStream, overrideOnRead)
{
	zval *callback;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->on_read, callback);
}

static PHP_METHOD(ProxyStream, overrideOnClose)
{
	zval *callback;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(callback)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->on_close, callback);
}

static PHP_METHOD(ProxyStream, close)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	if (intern->closed) {
		return;
	}

	if (!Z_ISUNDEF(intern->on_close) && Z_TYPE(intern->on_close) != IS_NULL) {
		zend_fcall_info fci;
		zend_fcall_info_cache fcc;

		if (zend_fcall_info_init(&intern->on_close, 0, &fci, &fcc, NULL, NULL) == SUCCESS) {
			fci.param_count = 0;
			fci.params = NULL;
			fci.retval = &ret;
			zend_call_function(&fci, &fcc);
		}
		zval_ptr_dtor(&ret);
	}

	intern->closed = 1;

	if (!raidkon_proxy_is_closed(intern)) {
		ZVAL_UNDEF(&arg1);
		ZVAL_UNDEF(&arg2);
		raidkon_proxy_call_rs(intern, "close", &ret, 0, &arg1, &arg2);
		zval_ptr_dtor(&ret);
	}
}

static PHP_METHOD(ProxyStream, isClosed)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(intern->closed || raidkon_proxy_is_closed(intern));
}

static PHP_METHOD(ProxyStream, shouldCloseHandlerWhenResourceCloses)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(!intern->closed && !raidkon_proxy_is_closed(intern));
}

static PHP_METHOD(ProxyStream, getUri)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "getUri", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_STRING || Z_TYPE(ret) == IS_NULL) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
}

static PHP_METHOD(ProxyStream, getMode)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "getMode", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_STRING) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_EMPTY_STRING();
	}
}

static PHP_METHOD(ProxyStream, read)
{
	zend_long length;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();

	if (!Z_ISUNDEF(intern->on_read) && Z_TYPE(intern->on_read) != IS_NULL) {
		zval args[2], ret, inner_cb;
		zend_fcall_info fci;
		zend_fcall_info_cache fcc;

		ZVAL_LONG(&args[0], length);
		raidkon_proxy_make_method_callable(Z_OBJ_P(ZEND_THIS), "readInner", &inner_cb);
		ZVAL_COPY(&args[1], &inner_cb);

		if (zend_fcall_info_init(&intern->on_read, 0, &fci, &fcc, NULL, NULL) == SUCCESS) {
			fci.param_count = 2;
			fci.params = args;
			fci.retval = &ret;
			if (zend_call_function(&fci, &fcc) == SUCCESS && Z_TYPE(ret) == IS_STRING) {
				RETVAL_STR_COPY(Z_STR(ret));
			} else {
				RETURN_EMPTY_STRING();
			}
			zval_ptr_dtor(&ret);
		} else {
			RETURN_EMPTY_STRING();
		}
		zval_ptr_dtor(&inner_cb);
		return;
	}

	RETURN_STR(raidkon_proxy_read_inner_string(intern, length));
}

static PHP_METHOD(ProxyStream, write)
{
	zend_string *data;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	if (!Z_ISUNDEF(intern->on_write) && Z_TYPE(intern->on_write) != IS_NULL) {
		size_t input_len = ZSTR_LEN(data);
		zval args[2], ret, inner_cb;
		zend_fcall_info fci;
		zend_fcall_info_cache fcc;

		if (input_len == 0) {
			RETURN_LONG(0);
		}

		ZVAL_STR_COPY(&args[0], data);
		raidkon_proxy_make_method_callable(Z_OBJ_P(ZEND_THIS), "writeInner", &inner_cb);
		ZVAL_COPY(&args[1], &inner_cb);

		if (zend_fcall_info_init(&intern->on_write, 0, &fci, &fcc, NULL, NULL) != SUCCESS) {
			zval_ptr_dtor(&inner_cb);
			RETURN_LONG(0);
		}
		fci.param_count = 2;
		fci.params = args;
		fci.retval = &ret;
		if (zend_call_function(&fci, &fcc) != SUCCESS
			|| Z_TYPE(ret) != IS_LONG) {
			zval_ptr_dtor(&inner_cb);
			RETURN_LONG(0);
		}

		zend_long backing_written = Z_LVAL(ret);
		zval_ptr_dtor(&ret);
		zval_ptr_dtor(&inner_cb);

		if (backing_written <= 0) {
			RETURN_LONG(0);
		}
		if ((size_t) backing_written < input_len) {
			zend_throw_exception(
				raidkon_unified_exceptions_runtime_exception_ce,
				"ProxyStream writeInner returned less bytes than expected",
				0
			);
			RETURN_THROWS();
		}

		raidkon_proxy_maybe_pump_embed_stdin_relays(intern);

		RETURN_LONG((zend_long) input_len);
	}

	RETURN_LONG(raidkon_proxy_write_inner(intern, data));
}

static PHP_METHOD(ProxyStream, eof)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	if (intern->closed) {
		RETURN_TRUE;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "eof", &ret, 0, &arg1, &arg2);
	{
		bool eof = Z_TYPE(ret) == IS_TRUE;
		zval_ptr_dtor(&ret);
		RETURN_BOOL(eof);
	}
}

static PHP_METHOD(ProxyStream, flush)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	if (intern->closed) {
		return;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "flush", &ret, 0, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyStream, seek)
{
	zend_long offset, whence;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(whence)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		RETURN_LONG(-1);
	}

	ZVAL_LONG(&arg1, offset);
	ZVAL_LONG(&arg2, whence);
	raidkon_proxy_call_rs(intern, "seek", &ret, 2, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETURN_LONG(-1);
	}
}

static PHP_METHOD(ProxyStream, tell)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	if (intern->closed) {
		RETURN_LONG(0);
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "tell", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETURN_LONG(0);
	}
}

static PHP_METHOD(ProxyStream, getStat)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	if (intern->closed) {
		RETURN_NULL();
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "getStat", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_OBJECT || Z_TYPE(ret) == IS_NULL) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
}

#define RAIDKON_PROXY_FORWARD_BOOL(method) \
static PHP_METHOD(ProxyStream, method) \
{ \
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS)); \
	zval ret, arg1, arg2; \
	bool value; \
	ZVAL_UNDEF(&arg1); \
	ZVAL_UNDEF(&arg2); \
	raidkon_proxy_call_rs(intern, #method, &ret, 0, &arg1, &arg2); \
	value = Z_TYPE(ret) == IS_TRUE; \
	zval_ptr_dtor(&ret); \
	RETURN_BOOL(value); \
}

RAIDKON_PROXY_FORWARD_BOOL(isReadable)
RAIDKON_PROXY_FORWARD_BOOL(isWritable)
RAIDKON_PROXY_FORWARD_BOOL(isSeekable)
RAIDKON_PROXY_FORWARD_BOOL(isBinary)
RAIDKON_PROXY_FORWARD_BOOL(isTimedOut)
RAIDKON_PROXY_FORWARD_BOOL(isBlocking)

static PHP_METHOD(ProxyStream, getUnreadBytes)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "getUnreadBytes", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_LONG) {
		RETVAL_LONG(Z_LVAL(ret));
	} else {
		RETVAL_LONG(0);
	}
	zval_ptr_dtor(&ret);
}

#define RAIDKON_PROXY_FORWARD_BOOL_CLOSED(method) \
static PHP_METHOD(ProxyStream, method) \
{ \
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS)); \
	zval ret, arg1, arg2; \
	bool value; \
	if (intern->closed) { \
		RETURN_FALSE; \
	} \
	ZVAL_UNDEF(&arg1); \
	ZVAL_UNDEF(&arg2); \
	raidkon_proxy_call_rs(intern, #method, &ret, 0, &arg1, &arg2); \
	value = Z_TYPE(ret) == IS_TRUE; \
	zval_ptr_dtor(&ret); \
	RETURN_BOOL(value); \
}

RAIDKON_PROXY_FORWARD_BOOL_CLOSED(isReadableForSelect)
RAIDKON_PROXY_FORWARD_BOOL_CLOSED(isWritableForSelect)
RAIDKON_PROXY_FORWARD_BOOL_CLOSED(isExceptForSelect)

static PHP_METHOD(ProxyStream, setBlocking)
{
	bool blocking;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_BOOL(blocking)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		return;
	}

	ZVAL_BOOL(&arg1, blocking);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "setBlocking", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyStream, setReadTimeout)
{
	zend_long seconds, microseconds = 0;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(seconds)
		Z_PARAM_LONG(microseconds)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		return;
	}

	ZVAL_LONG(&arg1, seconds);
	ZVAL_LONG(&arg2, microseconds);
	raidkon_proxy_call_rs(intern, "setReadTimeout", &ret, 2, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyStream, setChunkSize)
{
	zend_long size;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		return;
	}

	ZVAL_LONG(&arg1, size);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "setChunkSize", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyStream, setReadBuffer)
{
	zend_long size;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		return;
	}

	ZVAL_LONG(&arg1, size);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "setReadBuffer", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

static PHP_METHOD(ProxyStream, setWriteBuffer)
{
	zend_long size;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		return;
	}

	ZVAL_LONG(&arg1, size);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "setWriteBuffer", &ret, 1, &arg1, &arg2);
	zval_ptr_dtor(&ret);
}

#define RAIDKON_PROXY_FORWARD_LONG(method) \
static PHP_METHOD(ProxyStream, method) \
{ \
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS)); \
	zval ret, arg1, arg2; \
	ZVAL_UNDEF(&arg1); \
	ZVAL_UNDEF(&arg2); \
	raidkon_proxy_call_rs(intern, #method, &ret, 0, &arg1, &arg2); \
	if (Z_TYPE(ret) == IS_LONG) { \
		RETVAL_LONG(Z_LVAL(ret)); \
	} else { \
		RETVAL_LONG(0); \
	} \
	zval_ptr_dtor(&ret); \
}

RAIDKON_PROXY_FORWARD_LONG(getReadTimeoutSeconds)
RAIDKON_PROXY_FORWARD_LONG(getReadTimeoutMicroseconds)
RAIDKON_PROXY_FORWARD_LONG(getChunkSize)
RAIDKON_PROXY_FORWARD_LONG(getReadBuffer)
RAIDKON_PROXY_FORWARD_LONG(getWriteBuffer)

RAIDKON_PROXY_FORWARD_BOOL(supportsLock)

static PHP_METHOD(ProxyStream, lock)
{
	zval *operation;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(operation, raidkon_unified_stream_lock_operation_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (intern->closed) {
		RETURN_FALSE;
	}

	ZVAL_COPY(&arg1, operation);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "lock", &ret, 1, &arg1, &arg2);
	{
		bool value = Z_TYPE(ret) == IS_TRUE;
		zval_ptr_dtor(&ret);
		RETURN_BOOL(value);
	}
}

static PHP_METHOD(ProxyStream, unlock)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;
	bool value;

	if (intern->closed) {
		RETURN_FALSE;
	}

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "unlock", &ret, 0, &arg1, &arg2);
	value = Z_TYPE(ret) == IS_TRUE;
	zval_ptr_dtor(&ret);
	RETURN_BOOL(value);
}

RAIDKON_PROXY_FORWARD_BOOL_CLOSED(isTty)
RAIDKON_PROXY_FORWARD_BOOL_CLOSED(isLocal)

static PHP_METHOD(ProxyStream, readInner)
{
	zend_long length;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_STR(raidkon_proxy_read_inner_string(intern, length));
}

static PHP_METHOD(ProxyStream, writeInner)
{
	zend_string *data;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_LONG(raidkon_proxy_write_inner(intern, data));
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_socket_proxy_construct, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, socket, raidkon\\unified\\stream\\interfaces\\SocketStreamInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_socket_proxy_ofSocket, 0, 1, raidkon\\unified\\stream\\SocketProxyStream, 0)
	ZEND_ARG_OBJ_INFO(0, stream, raidkon\\unified\\stream\\interfaces\\SocketStreamInterface, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_socket_getStreamType, 0, 0, raidkon\\unified\\polyfill\\stream\\enums\\StreamType, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_socket_getCryptoMeta, 0, 0, MAY_BE_OBJECT|MAY_BE_NULL)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_socket_enableCrypto, 0, 2, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, enable, _IS_BOOL, 0)
	ZEND_ARG_OBJ_INFO(0, method, raidkon\\unified\\stream\\enums\\CryptoMethod, 1)
ZEND_END_ARG_INFO()

static PHP_METHOD(SocketProxyStream, __construct)
{
	zval *socket;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(socket, raidkon_unified_socket_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_COPY(&intern->rs, socket);
}

static PHP_METHOD(SocketProxyStream, ofSocket)
{
	zval *socket, proxy_zv;
	zend_object *proxy;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(socket, raidkon_unified_socket_stream_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	object_init_ex(&proxy_zv, raidkon_unified_socket_proxy_stream_ce);
	proxy = Z_OBJ(proxy_zv);
	ZVAL_OBJ_COPY(&raidkon_proxy_stream_from_obj(proxy)->rs, Z_OBJ_P(socket));
	RETURN_OBJ(proxy);
}

#define RAIDKON_SOCKET_FORWARD(method) \
static PHP_METHOD(SocketProxyStream, method) \
{ \
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS)); \
	zval ret, arg1, arg2; \
	ZVAL_UNDEF(&arg1); \
	ZVAL_UNDEF(&arg2); \
	zend_call_method(Z_OBJ(intern->rs), Z_OBJCE(intern->rs), NULL, #method, strlen(#method), &ret, 0, &arg1, &arg2); \
	if (Z_TYPE(ret) == IS_OBJECT || Z_TYPE(ret) == IS_NULL) { \
		RETVAL_COPY_VALUE(&ret); \
	} else if (Z_TYPE(ret) == IS_TRUE || Z_TYPE(ret) == IS_FALSE) { \
		RETURN_BOOL(Z_TYPE(ret) == IS_TRUE); \
	} else { \
		zval_ptr_dtor(&ret); \
		RETURN_NULL(); \
	} \
}

static PHP_METHOD(SocketProxyStream, getStreamType)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		Z_OBJ(intern->rs),
		Z_OBJCE(intern->rs),
		NULL,
		"getStreamType",
		sizeof("getStreamType") - 1,
		&ret,
		0,
		&arg1,
		&arg2
	);
	if (Z_TYPE(ret) == IS_OBJECT) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
}

static PHP_METHOD(SocketProxyStream, isCryptoEnabled)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	zend_call_method(
		Z_OBJ(intern->rs),
		Z_OBJCE(intern->rs),
		NULL,
		"isCryptoEnabled",
		sizeof("isCryptoEnabled") - 1,
		&ret,
		0,
		&arg1,
		&arg2
	);
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

RAIDKON_SOCKET_FORWARD(getCryptoMeta)

static PHP_METHOD(SocketProxyStream, enableCrypto)
{
	bool enable;
	zval *method = NULL;
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_BOOL(enable)
		Z_PARAM_OPTIONAL
		Z_PARAM_OBJECT_OF_CLASS_OR_NULL(method, raidkon_unified_stream_crypto_method_ce)
	ZEND_PARSE_PARAMETERS_END();

	ZVAL_BOOL(&arg1, enable);
	if (method) {
		ZVAL_COPY(&arg2, method);
		raidkon_proxy_call_rs(intern, "enableCrypto", &ret, 2, &arg1, &arg2);
	} else {
		ZVAL_NULL(&arg2);
		raidkon_proxy_call_rs(intern, "enableCrypto", &ret, 2, &arg1, &arg2);
	}
	RETURN_BOOL(Z_TYPE(ret) == IS_TRUE);
}

static PHP_METHOD(ProxyStream, getInnerStream)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(getThis()));

	if (Z_TYPE(intern->rs) == IS_OBJECT) {
		RETURN_OBJ_COPY(Z_OBJ(intern->rs));
	}

	RETURN_NULL();
}

static PHP_METHOD(ProxyStream, getStreamType)
{
	raidkon_proxy_stream_object *intern = raidkon_proxy_stream_from_obj(Z_OBJ_P(ZEND_THIS));
	zval ret, arg1, arg2;

	ZVAL_UNDEF(&arg1);
	ZVAL_UNDEF(&arg2);
	raidkon_proxy_call_rs(intern, "getStreamType", &ret, 0, &arg1, &arg2);
	if (Z_TYPE(ret) == IS_OBJECT) {
		RETVAL_COPY_VALUE(&ret);
	} else {
		zval_ptr_dtor(&ret);
		RETURN_NULL();
	}
}

static const zend_function_entry raidkon_unified_proxy_stream_methods[] = {
	PHP_ME(ProxyStream, __construct, arginfo_raidkon_proxy_stream_construct, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, createWrite, arginfo_raidkon_proxy_stream_createWrite, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(ProxyStream, createRead, arginfo_raidkon_proxy_stream_createRead, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(ProxyStream, of, arginfo_raidkon_proxy_stream_of, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(ProxyStream, getInnerStream, arginfo_raidkon_proxy_void, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getStreamType, arginfo_raidkon_socket_getStreamType, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, overrideOnWrite, arginfo_raidkon_proxy_overrideOnWrite, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, overrideOnRead, arginfo_raidkon_proxy_overrideOnRead, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, overrideOnClose, arginfo_raidkon_proxy_overrideOnClose, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, close, arginfo_raidkon_proxy_void, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isClosed, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getUri, arginfo_raidkon_proxy_getUri, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getMode, arginfo_raidkon_proxy_getMode, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, read, arginfo_raidkon_proxy_read, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, write, arginfo_raidkon_proxy_write, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, eof, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, flush, arginfo_raidkon_proxy_void, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, seek, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, tell, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getStat, arginfo_raidkon_proxy_getStat, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isReadable, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isWritable, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isSeekable, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isBinary, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isTimedOut, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isBlocking, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getUnreadBytes, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isReadableForSelect, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isWritableForSelect, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isExceptForSelect, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, setBlocking, arginfo_raidkon_proxy_setBlocking, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, setReadTimeout, arginfo_raidkon_proxy_setReadTimeout, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, setChunkSize, arginfo_raidkon_proxy_setChunkSize, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, setReadBuffer, arginfo_raidkon_proxy_setReadBuffer, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, setWriteBuffer, arginfo_raidkon_proxy_setWriteBuffer, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getReadTimeoutSeconds, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getReadTimeoutMicroseconds, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getChunkSize, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getReadBuffer, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, getWriteBuffer, arginfo_raidkon_proxy_seek, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, supportsLock, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, lock, arginfo_raidkon_proxy_lock, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, unlock, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isTty, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, isLocal, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, readInner, arginfo_raidkon_proxy_read, ZEND_ACC_PUBLIC)
	PHP_ME(ProxyStream, writeInner, arginfo_raidkon_proxy_write, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

static const zend_function_entry raidkon_unified_socket_proxy_stream_methods[] = {
	PHP_ME(SocketProxyStream, __construct, arginfo_raidkon_socket_proxy_construct, ZEND_ACC_PUBLIC)
	PHP_ME(SocketProxyStream, ofSocket, arginfo_raidkon_socket_proxy_ofSocket, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(SocketProxyStream, getStreamType, arginfo_raidkon_socket_getStreamType, ZEND_ACC_PUBLIC)
	PHP_ME(SocketProxyStream, getCryptoMeta, arginfo_raidkon_socket_getCryptoMeta, ZEND_ACC_PUBLIC)
	PHP_ME(SocketProxyStream, isCryptoEnabled, arginfo_raidkon_proxy_bool, ZEND_ACC_PUBLIC)
	PHP_ME(SocketProxyStream, enableCrypto, arginfo_raidkon_socket_enableCrypto, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

zend_object *raidkon_unified_proxy_stream_inner_handler(zend_object *handler)
{
	raidkon_proxy_stream_object *proxy;

	if (!handler || !raidkon_unified_proxy_stream_ce
		|| !instanceof_function(handler->ce, raidkon_unified_proxy_stream_ce)) {
		return NULL;
	}

	proxy = raidkon_proxy_stream_from_obj(handler);
	if (Z_TYPE(proxy->rs) != IS_OBJECT) {
		return NULL;
	}

	return Z_OBJ(proxy->rs);
}

void raidkon_unified_stream_proxy_minit(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\stream\\ProxyStream", raidkon_unified_proxy_stream_methods);
	raidkon_unified_proxy_stream_ce = zend_register_internal_class(&ce);
	zend_class_implements(raidkon_unified_proxy_stream_ce, 1, raidkon_unified_stream_interface_ce);

	raidkon_proxy_stream_handlers = *zend_get_std_object_handlers();
	raidkon_proxy_stream_handlers.offset = XtOffsetOf(raidkon_proxy_stream_object, std);
	raidkon_proxy_stream_handlers.free_obj = raidkon_proxy_stream_free_obj;
	raidkon_proxy_stream_handlers.clone_obj = NULL;
	raidkon_unified_proxy_stream_ce->create_object = raidkon_proxy_stream_create_obj;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\stream\\SocketProxyStream", raidkon_unified_socket_proxy_stream_methods);
	raidkon_unified_socket_proxy_stream_ce = zend_register_internal_class_ex(&ce, raidkon_unified_proxy_stream_ce);
	raidkon_unified_socket_proxy_stream_ce->ce_flags |= ZEND_ACC_FINAL;
	zend_class_implements(raidkon_unified_socket_proxy_stream_ce, 1, raidkon_unified_socket_stream_interface_ce);
}

void raidkon_unified_stream_proxy_mshutdown(void)
{
}
