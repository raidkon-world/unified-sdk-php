#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_enum.h"
#include "stream_enums.h"

zend_class_entry *raidkon_unified_stream_lock_operation_ce;
zend_class_entry *raidkon_unified_stream_crypto_method_ce;
zend_class_entry *raidkon_unified_stream_type_ce;

static void raidkon_unified_stream_register_string_enum_case(
	zend_class_entry *ce,
	const char *case_name,
	const char *value
)
{
	zval backing;
	zend_string *str = zend_string_init(value, strlen(value), 1);

	ZVAL_STR(&backing, str);
	zend_enum_add_case_cstr(ce, case_name, &backing);
	zend_string_release(str);
}

static bool raidkon_unified_stream_type_value_is_io(const char *value)
{
	return strcmp(value, "STDIO") == 0
		|| strcmp(value, "process") == 0
		|| strcmp(value, "memory") == 0
		|| strcmp(value, "temp") == 0
		|| strcmp(value, "input") == 0
		|| strcmp(value, "output") == 0
		|| strcmp(value, "raidkon unified") == 0
		|| strcmp(value, "tcp_socket") == 0
		|| strcmp(value, "udp_socket") == 0
		|| strcmp(value, "tcp_socket/ssl") == 0;
}

static bool raidkon_unified_stream_type_value_is_socket(const char *value)
{
	return strcmp(value, "tcp_socket") == 0
		|| strcmp(value, "udp_socket") == 0
		|| strcmp(value, "tcp_socket/ssl") == 0;
}

static const char *raidkon_unified_stream_type_value(zend_object *obj)
{
	zval *value = zend_enum_fetch_case_value(obj);

	if (!value || Z_TYPE_P(value) != IS_STRING) {
		return "";
	}

	return Z_STRVAL_P(value);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_toMetaString, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_MASK_EX(arginfo_raidkon_stream_type_fromMetaString, 0, 1, MAY_BE_OBJECT|MAY_BE_NULL)
	ZEND_ARG_TYPE_INFO(0, streamType, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_isIo, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_isSocket, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_isDirectory, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_matchesDirectoryStreamInterface, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_matchesSocketStreamInterface, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_stream_type_matchesIoStreamInterface, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

static PHP_METHOD(StreamType, toMetaString)
{
	zval *value = zend_enum_fetch_case_value(Z_OBJ_P(ZEND_THIS));

	if (!value || Z_TYPE_P(value) != IS_STRING) {
		RETURN_EMPTY_STRING();
	}

	RETURN_STR_COPY(Z_STR_P(value));
}

static PHP_METHOD(StreamType, fromMetaString)
{
	zend_string *stream_type;
	zend_object *case_obj;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(stream_type)
	ZEND_PARSE_PARAMETERS_END();

	if (zend_enum_get_case_by_value(&case_obj, raidkon_unified_stream_type_ce, 0, stream_type, 1) == SUCCESS) {
		RETURN_OBJ_COPY(case_obj);
	}

	RETURN_NULL();
}

static PHP_METHOD(StreamType, isIo)
{
	const char *value = raidkon_unified_stream_type_value(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(raidkon_unified_stream_type_value_is_io(value));
}

static PHP_METHOD(StreamType, isSocket)
{
	const char *value = raidkon_unified_stream_type_value(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(raidkon_unified_stream_type_value_is_socket(value));
}

static PHP_METHOD(StreamType, isDirectory)
{
	const char *value = raidkon_unified_stream_type_value(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(strcmp(value, "directory") == 0);
}

static PHP_METHOD(StreamType, matchesDirectoryStreamInterface)
{
	const char *value = raidkon_unified_stream_type_value(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(strcmp(value, "directory") == 0);
}

static PHP_METHOD(StreamType, matchesSocketStreamInterface)
{
	const char *value = raidkon_unified_stream_type_value(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(raidkon_unified_stream_type_value_is_socket(value));
}

static PHP_METHOD(StreamType, matchesIoStreamInterface)
{
	const char *value = raidkon_unified_stream_type_value(Z_OBJ_P(ZEND_THIS));

	RETURN_BOOL(
		raidkon_unified_stream_type_value_is_io(value)
		&& !raidkon_unified_stream_type_value_is_socket(value)
	);
}

static const zend_function_entry raidkon_unified_stream_type_methods[] = {
	PHP_ME(StreamType, toMetaString, arginfo_raidkon_stream_type_toMetaString, ZEND_ACC_PUBLIC)
	PHP_ME(StreamType, fromMetaString, arginfo_raidkon_stream_type_fromMetaString, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	PHP_ME(StreamType, isIo, arginfo_raidkon_stream_type_isIo, ZEND_ACC_PUBLIC)
	PHP_ME(StreamType, isSocket, arginfo_raidkon_stream_type_isSocket, ZEND_ACC_PUBLIC)
	PHP_ME(StreamType, isDirectory, arginfo_raidkon_stream_type_isDirectory, ZEND_ACC_PUBLIC)
	PHP_ME(StreamType, matchesDirectoryStreamInterface, arginfo_raidkon_stream_type_matchesDirectoryStreamInterface, ZEND_ACC_PUBLIC)
	PHP_ME(StreamType, matchesSocketStreamInterface, arginfo_raidkon_stream_type_matchesSocketStreamInterface, ZEND_ACC_PUBLIC)
	PHP_ME(StreamType, matchesIoStreamInterface, arginfo_raidkon_stream_type_matchesIoStreamInterface, ZEND_ACC_PUBLIC)
	PHP_FE_END
};

void raidkon_unified_stream_enums_minit(void)
{
	zend_class_entry *ce;

	ce = zend_register_internal_enum(
		"raidkon\\unified\\stream\\enums\\LockOperation",
		IS_STRING,
		NULL
	);
	raidkon_unified_stream_lock_operation_ce = ce;
	raidkon_unified_stream_register_string_enum_case(ce, "Shared", "shared");
	raidkon_unified_stream_register_string_enum_case(ce, "Exclusive", "exclusive");
	raidkon_unified_stream_register_string_enum_case(ce, "SharedNonBlocking", "shared_non_blocking");
	raidkon_unified_stream_register_string_enum_case(ce, "ExclusiveNonBlocking", "exclusive_non_blocking");

	ce = zend_register_internal_enum(
		"raidkon\\unified\\stream\\enums\\CryptoMethod",
		IS_STRING,
		NULL
	);
	raidkon_unified_stream_crypto_method_ce = ce;
	raidkon_unified_stream_register_string_enum_case(ce, "TlsClient", "tls_client");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsServer", "tls_server");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsAnyClient", "tls_any_client");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsAnyServer", "tls_any_server");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsV12Client", "tls_v1_2_client");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsV12Server", "tls_v1_2_server");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsV13Client", "tls_v1_3_client");
	raidkon_unified_stream_register_string_enum_case(ce, "TlsV13Server", "tls_v1_3_server");

	ce = zend_register_internal_enum(
		"raidkon\\unified\\polyfill\\stream\\enums\\StreamType",
		IS_STRING,
		raidkon_unified_stream_type_methods
	);
	raidkon_unified_stream_type_ce = ce;
	raidkon_unified_stream_register_string_enum_case(ce, "Stdio", "STDIO");
	raidkon_unified_stream_register_string_enum_case(ce, "Process", "process");
	raidkon_unified_stream_register_string_enum_case(ce, "TcpSocket", "tcp_socket");
	raidkon_unified_stream_register_string_enum_case(ce, "UdpSocket", "udp_socket");
	raidkon_unified_stream_register_string_enum_case(ce, "TcpSocketSsl", "tcp_socket/ssl");
	raidkon_unified_stream_register_string_enum_case(ce, "Memory", "memory");
	raidkon_unified_stream_register_string_enum_case(ce, "Temp", "temp");
	raidkon_unified_stream_register_string_enum_case(ce, "Directory", "directory");
	raidkon_unified_stream_register_string_enum_case(ce, "Input", "input");
	raidkon_unified_stream_register_string_enum_case(ce, "Output", "output");
	raidkon_unified_stream_register_string_enum_case(ce, "RaidkonUnified", "raidkon unified");
}

void raidkon_unified_stream_enums_mshutdown(void)
{
}
