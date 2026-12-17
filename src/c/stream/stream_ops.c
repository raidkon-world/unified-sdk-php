/*
 * Native php_stream_ops для StreamInterface / SocketStreamInterface / DirectoryStreamInterface.
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "main/php_streams.h"
#include "main/php_network.h"
#include "Zend/zend_interfaces.h"
#include "stream_ops.h"
#include "../bootstrap.h"

#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <errno.h>
#include <dlfcn.h>
#include <dirent.h>
#include <sys/ioctl.h>

#ifndef POLLRDHUP
#define POLLRDHUP 0
#endif

#define RAIDKON_STREAM_INTERFACE "raidkon\\unified\\stream\\interfaces\\StreamInterface"
#define RAIDKON_SOCKET_STREAM_INTERFACE "raidkon\\unified\\stream\\interfaces\\SocketStreamInterface"
#define RAIDKON_DIRECTORY_STREAM_INTERFACE "raidkon\\unified\\polyfill\\stream\\interfaces\\DirectoryStreamInterface"
#define RAIDKON_STAT_INFO_CLASS "raidkon\\unified\\fs\\StatInfo"
#define RAIDKON_UNIFIED_POLL_INVALID (-1)

static bool raidkon_unified_native_pipe_poll_eof(php_stream *native)
{
	int fd;
	struct pollfd pfd;
	int avail = 0;

	if (!native || native->eof) {
		return 1;
	}

	fd = -1;
	if (php_stream_cast(native, PHP_STREAM_AS_FD_FOR_SELECT | PHP_STREAM_CAST_INTERNAL, (void *) &fd, 0) != SUCCESS) {
		fd = -1;
	}

	if (fd < 0) {
		return 0;
	}

	/* Данные ещё есть — это не EOF, даже если пайп уже закрыт писателем:
	 * прочитать остаток обязан вызывающий. */
	if (ioctl(fd, FIONREAD, &avail) == 0 && avail > 0) {
		return 0;
	}

	memset(&pfd, 0, sizeof(pfd));
	pfd.fd = fd;
	pfd.events = POLLIN;
#ifdef POLLRDHUP
	pfd.events |= POLLRDHUP;
#endif
	if (poll(&pfd, 1, 0) < 0) {
		return 0;
	}

	/* Обычный pipe: писатель закрыл конец — poll отдаёт POLLHUP (и
	 * POLLRDHUP на Linux). Это и есть конец данных, ждать больше нечего. */
	if (pfd.revents & POLLHUP) {
		return 1;
	}
#ifdef POLLRDHUP
	if (pfd.revents & POLLRDHUP) {
		return 1;
	}
#endif

	/* Embed-релей закрыт и данных не осталось — тоже конец. Проверка
	 * embed-специфична: для обычного пайпа она не применима. */
	if (raidkon_unified_embed_proc_pipe_relay_closed(fd)) {
		return 1;
	}

	return 0;
}

static void raidkon_unified_stream_ops_maybe_pump_embed_proc_pipes_on_read(php_stream *stream)
{
	if (!stream || !raidkon_unified_stream_is_embed_os_proc_pipe_stream(stream)) {
		return;
	}

	raidkon_unified_stream_embed_deliver_deferred_on_stdout_read();
}

static void raidkon_unified_stream_ops_maybe_pump_embed_proc_pipes_on_write(php_stream *stream)
{
	if (!stream || !raidkon_unified_stream_is_embed_os_proc_pipe_stream(stream)) {
		return;
	}

	raidkon_unified_stream_embed_leave_select_after_stdin_write();
	raidkon_unified_stream_embed_pump_stdin_relays();
}

typedef enum {
	RAIDKON_UNIFIED_KIND_IO = 1,
	RAIDKON_UNIFIED_KIND_SOCKET = 2,
	RAIDKON_UNIFIED_KIND_DIRECTORY = 3,
} raidkon_unified_stream_kind;

typedef struct {
	zval handler;
	raidkon_unified_stream_kind kind;
	bool native_backed;
	int poll_r;
	int poll_w;
} raidkon_unified_stream_data;

static zend_object *raidkon_unified_stream_handler(raidkon_unified_stream_data *data)
{
	if (!data || Z_TYPE(data->handler) != IS_OBJECT) {
		return NULL;
	}

	return Z_OBJ(data->handler);
}

static zend_class_entry *raidkon_unified_lookup_interface_ce(const char *name)
{
	zend_string *ce_name;
	zend_class_entry *ce;

	raidkon_unified_bootstrap_spl_classes();

	ce_name = zend_string_init(name, strlen(name), 0);
	ce = zend_lookup_class(ce_name);
	zend_string_release(ce_name);

	return ce;
}

static bool raidkon_unified_instanceof(zend_object *object, const char *interface_name)
{
	zend_class_entry *interface_ce;

	interface_ce = raidkon_unified_lookup_interface_ce(interface_name);
	if (!interface_ce) {
		return 0;
	}

	return instanceof_function(object->ce, interface_ce);
}

static bool raidkon_unified_stream_invoke(
	raidkon_unified_stream_data *data,
	const char *method,
	zval *retval,
	uint32_t argc,
	zval *arg1,
	zval *arg2
)
{
	{
		zend_object *handler = raidkon_unified_stream_handler(data);

		if (!handler) {
			ZVAL_UNDEF(retval);
			return 0;
		}

		raidkon_unified_bootstrap_spl_classes();

		ZVAL_UNDEF(retval);
		zend_call_method(
			handler,
			handler->ce,
			NULL,
			method,
			strlen(method),
			retval,
			argc,
			argc > 0 ? arg1 : NULL,
			argc > 1 ? arg2 : NULL
		);
	}

	return Z_TYPE_P(retval) != IS_UNDEF;
}

static bool raidkon_unified_handler_bool(raidkon_unified_stream_data *data, const char *method)
{
	zval retval;
	bool result = 0;

	if (!raidkon_unified_stream_invoke(data, method, &retval, 0, NULL, NULL)) {
		return 0;
	}

	result = Z_TYPE(retval) == IS_TRUE;
	zval_ptr_dtor(&retval);

	return result;
}

static zend_long raidkon_unified_handler_long(raidkon_unified_stream_data *data, const char *method)
{
	zval retval;
	zend_long result = 0;

	if (!raidkon_unified_stream_invoke(data, method, &retval, 0, NULL, NULL)) {
		return 0;
	}

	if (Z_TYPE(retval) == IS_LONG) {
		result = Z_LVAL(retval);
	}
	zval_ptr_dtor(&retval);

	return result;
}

static char *raidkon_unified_handler_stream_type_string(raidkon_unified_stream_data *data)
{
	zval retval;
	zval *value_prop;
	char *type = NULL;

	if (!raidkon_unified_stream_invoke(data, "getStreamType", &retval, 0, NULL, NULL)) {
		return NULL;
	}

	if (Z_TYPE(retval) != IS_OBJECT) {
		zval_ptr_dtor(&retval);
		return NULL;
	}

	value_prop = zend_read_property(
		Z_OBJCE(retval),
		Z_OBJ(retval),
		"value",
		sizeof("value") - 1,
		1,
		NULL
	);
	if (value_prop && Z_TYPE_P(value_prop) == IS_STRING && Z_STRLEN_P(value_prop) > 0) {
		type = estrdup(Z_STRVAL_P(value_prop));
	}
	zval_ptr_dtor(&retval);

	return type;
}

static char *raidkon_unified_handler_mode(raidkon_unified_stream_data *data)
{
	zval retval;
	char *mode = NULL;

	if (!raidkon_unified_stream_invoke(data, "getMode", &retval, 0, NULL, NULL)) {
		return NULL;
	}

	if (Z_TYPE(retval) == IS_STRING && Z_STRLEN(retval) > 0) {
		mode = estrdup(Z_STRVAL(retval));
	}
	zval_ptr_dtor(&retval);

	return mode;
}

static char *raidkon_unified_handler_uri(raidkon_unified_stream_data *data)
{
	zval retval;
	char *uri = NULL;

	if (!raidkon_unified_stream_invoke(data, "getUri", &retval, 0, NULL, NULL)) {
		return NULL;
	}

	if (Z_TYPE(retval) == IS_STRING && Z_STRLEN(retval) > 0) {
		uri = estrdup(Z_STRVAL(retval));
	}
	zval_ptr_dtor(&retval);

	return uri;
}

static zend_long raidkon_unified_stat_info_prop(zval *stat_info, const char *name, size_t name_len)
{
	zval *prop;

	if (Z_TYPE_P(stat_info) != IS_OBJECT) {
		return 0;
	}

	prop = zend_read_property(Z_OBJCE_P(stat_info), Z_OBJ_P(stat_info), name, name_len, 1, NULL);
	if (prop && Z_TYPE_P(prop) == IS_LONG) {
		return Z_LVAL_P(prop);
	}

	return 0;
}

static bool raidkon_unified_stat_info_to_stream_statbuf(zval *stat_info, php_stream_statbuf *ssb)
{
	zend_class_entry *stat_ce;

	stat_ce = raidkon_unified_lookup_interface_ce(RAIDKON_STAT_INFO_CLASS);
	if (!stat_ce || Z_TYPE_P(stat_info) != IS_OBJECT || !instanceof_function(Z_OBJCE_P(stat_info), stat_ce)) {
		return 0;
	}

	memset(ssb, 0, sizeof(*ssb));
	ssb->sb.st_dev = (dev_t) raidkon_unified_stat_info_prop(stat_info, "dev", sizeof("dev") - 1);
	ssb->sb.st_ino = (ino_t) raidkon_unified_stat_info_prop(stat_info, "ino", sizeof("ino") - 1);
	ssb->sb.st_mode = (mode_t) raidkon_unified_stat_info_prop(stat_info, "mode", sizeof("mode") - 1);
	ssb->sb.st_nlink = (nlink_t) raidkon_unified_stat_info_prop(stat_info, "nlink", sizeof("nlink") - 1);
	ssb->sb.st_uid = (uid_t) raidkon_unified_stat_info_prop(stat_info, "uid", sizeof("uid") - 1);
	ssb->sb.st_gid = (gid_t) raidkon_unified_stat_info_prop(stat_info, "gid", sizeof("gid") - 1);
	ssb->sb.st_rdev = (dev_t) raidkon_unified_stat_info_prop(stat_info, "rdev", sizeof("rdev") - 1);
	ssb->sb.st_size = (off_t) raidkon_unified_stat_info_prop(stat_info, "size", sizeof("size") - 1);
	ssb->sb.st_atime = (time_t) raidkon_unified_stat_info_prop(stat_info, "atime", sizeof("atime") - 1);
	ssb->sb.st_mtime = (time_t) raidkon_unified_stat_info_prop(stat_info, "mtime", sizeof("mtime") - 1);
	ssb->sb.st_ctime = (time_t) raidkon_unified_stat_info_prop(stat_info, "ctime", sizeof("ctime") - 1);
	ssb->sb.st_blksize = (blksize_t) raidkon_unified_stat_info_prop(stat_info, "blksize", sizeof("blksize") - 1);
	ssb->sb.st_blocks = (blkcnt_t) raidkon_unified_stat_info_prop(stat_info, "blocks", sizeof("blocks") - 1);

	return 1;
}

static bool raidkon_unified_stream_type_is_socket(const char *type)
{
	return type
		&& (
			strcmp(type, "tcp_socket") == 0
			|| strcmp(type, "udp_socket") == 0
			|| strcmp(type, "tcp_socket/ssl") == 0
		);
}

static bool raidkon_unified_stream_type_is_directory(const char *type)
{
	return type && strcmp(type, "directory") == 0;
}

static bool raidkon_unified_stream_type_is_io_non_socket(const char *type)
{
	if (!type) {
		return 0;
	}

	if (raidkon_unified_stream_type_is_directory(type) || raidkon_unified_stream_type_is_socket(type)) {
		return 0;
	}

	return strcmp(type, "STDIO") == 0
		|| strcmp(type, "process") == 0
		|| strcmp(type, "memory") == 0
		|| strcmp(type, "temp") == 0
		|| strcmp(type, "input") == 0
		|| strcmp(type, "output") == 0
		|| strcmp(type, "raidkon unified") == 0;
}

bool raidkon_unified_stream_validate_handler(zend_object *handler, char *error, size_t error_size)
{
	bool is_socket_iface;
	bool is_directory_iface;
	bool is_io_iface;
	char *stream_type = NULL;
	raidkon_unified_stream_data probe;

	if (!handler || error_size == 0) {
		return 0;
	}

	error[0] = '\0';
	memset(&probe, 0, sizeof(probe));
	ZVAL_OBJ(&probe.handler, handler);

	is_socket_iface = raidkon_unified_instanceof(handler, RAIDKON_SOCKET_STREAM_INTERFACE);
	is_directory_iface = raidkon_unified_instanceof(handler, RAIDKON_DIRECTORY_STREAM_INTERFACE);
	is_io_iface = raidkon_unified_instanceof(handler, RAIDKON_STREAM_INTERFACE);

	if (!is_socket_iface && !is_directory_iface && !is_io_iface) {
		snprintf(error, error_size,
			"stream must implement %s, %s or %s",
			RAIDKON_DIRECTORY_STREAM_INTERFACE,
			RAIDKON_STREAM_INTERFACE,
			RAIDKON_SOCKET_STREAM_INTERFACE);
		return 0;
	}

	stream_type = raidkon_unified_handler_stream_type_string(&probe);
	if (!stream_type) {
		snprintf(error, error_size, "getStreamType() must return a StreamType backed enum");
		return 0;
	}

	if (is_directory_iface) {
		if (!raidkon_unified_stream_type_is_directory(stream_type)) {
			snprintf(error, error_size,
				"%s requires getStreamType() StreamType::Directory, got \"%s\"",
				RAIDKON_DIRECTORY_STREAM_INTERFACE,
				stream_type);
			efree(stream_type);
			return 0;
		}
		efree(stream_type);
		return 1;
	}

	if (is_socket_iface) {
		if (!raidkon_unified_stream_type_is_socket(stream_type)) {
			snprintf(error, error_size,
				"%s requires getStreamType() tcp_socket, udp_socket or tcp_socket/ssl, got \"%s\"",
				RAIDKON_SOCKET_STREAM_INTERFACE,
				stream_type);
			efree(stream_type);
			return 0;
		}
		efree(stream_type);
		return 1;
	}

	if (!raidkon_unified_stream_type_is_io_non_socket(stream_type)) {
		snprintf(error, error_size,
			"%s requires a non-socket IO StreamType (STDIO, process, memory, temp, input, output, raidkon unified), got \"%s\"",
			RAIDKON_STREAM_INTERFACE,
			stream_type);
		efree(stream_type);
		return 0;
	}

	efree(stream_type);

	return 1;
}

static raidkon_unified_stream_kind raidkon_unified_detect_kind(zend_object *handler)
{
	if (raidkon_unified_instanceof(handler, RAIDKON_DIRECTORY_STREAM_INTERFACE)) {
		return RAIDKON_UNIFIED_KIND_DIRECTORY;
	}
	if (raidkon_unified_instanceof(handler, RAIDKON_SOCKET_STREAM_INTERFACE)) {
		return RAIDKON_UNIFIED_KIND_SOCKET;
	}

	return RAIDKON_UNIFIED_KIND_IO;
}

static void raidkon_unified_poll_pipe_close(raidkon_unified_stream_data *data)
{
	if (!data) {
		return;
	}

	if (data->poll_r != RAIDKON_UNIFIED_POLL_INVALID) {
		close(data->poll_r);
		data->poll_r = RAIDKON_UNIFIED_POLL_INVALID;
	}

	if (data->poll_w != RAIDKON_UNIFIED_POLL_INVALID) {
		close(data->poll_w);
		data->poll_w = RAIDKON_UNIFIED_POLL_INVALID;
	}
}

static int raidkon_unified_poll_pipe_set_nonblocking(int fd)
{
	int flags = fcntl(fd, F_GETFL, 0);

	if (flags == -1) {
		return -1;
	}

	if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
		return -1;
	}

	return 0;
}

static bool raidkon_unified_poll_pipe_ensure(raidkon_unified_stream_data *data)
{
	int fds[2];

	if (!data) {
		return 0;
	}

	if (data->poll_r != RAIDKON_UNIFIED_POLL_INVALID) {
		return 1;
	}

	if (pipe(fds) != 0) {
		return 0;
	}

	data->poll_r = fds[0];
	data->poll_w = fds[1];

	if (raidkon_unified_poll_pipe_set_nonblocking(data->poll_r) != 0
		|| raidkon_unified_poll_pipe_set_nonblocking(data->poll_w) != 0) {
		raidkon_unified_poll_pipe_close(data);
		return 0;
	}

	return 1;
}

static void raidkon_unified_poll_pipe_drain(int fd)
{
	char buf[64];
	ssize_t nread;

	if (fd == RAIDKON_UNIFIED_POLL_INVALID) {
		return;
	}

	for (;;) {
		nread = read(fd, buf, sizeof(buf));
		if (nread < 0 && errno == EINTR) {
			continue;
		}
		if (nread <= 0) {
			break;
		}
	}
}

static bool raidkon_unified_poll_pipe_has_pending(int fd)
{
	struct pollfd pfd;
	int rc;

	if (fd == RAIDKON_UNIFIED_POLL_INVALID) {
		return 0;
	}

	pfd.fd = fd;
	pfd.events = POLLIN;
	pfd.revents = 0;

	for (;;) {
		rc = poll(&pfd, 1, 0);
		if (rc < 0 && errno == EINTR) {
			continue;
		}
		break;
	}

	/* POLLHUP/POLLRDHUP — тоже «готово»: пайп закрыт писателем, и
	 * stream_select обязан проснуться, иначе читатель ждёт впустую.
	 *
	 * Без этого цикл «select → fread → select» замирал на таймауте после
	 * того, как все данные уже вычитаны: PHPUnit читает stdout подпроцесса
	 * именно так (DefaultPhpProcess::run), и каждый тест с
	 * @runInSeparateProcess ждал лишнюю секунду. Замер: proc_open('echo x')
	 * + чтение до EOF — 1.0046 с на последнем select при завершившемся
	 * процессе. */
	if (rc > 0 && (pfd.revents & POLLIN)) {
		return 1;
	}
	if (rc > 0 && (pfd.revents & POLLHUP)) {
		return 1;
	}
#ifdef POLLRDHUP
	if (rc > 0 && (pfd.revents & POLLRDHUP)) {
		return 1;
	}
#endif

	return 0;
}

static void raidkon_unified_poll_pipe_signal(int wfd)
{
	unsigned char byte = 1;
	ssize_t nwrite;

	if (wfd == RAIDKON_UNIFIED_POLL_INVALID) {
		return;
	}

	for (;;) {
		nwrite = write(wfd, &byte, 1);
		if (nwrite < 0 && errno == EINTR) {
			continue;
		}
		break;
	}
}

static void raidkon_unified_poll_pipe_fill(int rfd, int wfd)
{
	unsigned char buf[256];
	ssize_t nwrite;

	if (rfd == RAIDKON_UNIFIED_POLL_INVALID || wfd == RAIDKON_UNIFIED_POLL_INVALID) {
		return;
	}

	memset(buf, 1, sizeof(buf));

	for (;;) {
		nwrite = write(wfd, buf, sizeof(buf));
		if (nwrite <= 0) {
			if (nwrite < 0 && errno == EINTR) {
				continue;
			}
			break;
		}
		(void) rfd;
	}
}

/**
 * Синхронизирует виртуальный poll-fd с {@see isReadableForSelect()} /
 * {@see isWritableForSelect()} / {@see isExceptForSelect()} перед stream_select.
 */
static void raidkon_unified_poll_pipe_sync(raidkon_unified_stream_data *data, bool use_write_end)
{
	bool readable;
	bool writable;
	bool except;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return;
	}

	if (data->native_backed
		|| raidkon_unified_resource_stream_native_select_fd(raidkon_unified_stream_handler(data)) >= 0) {
		return;
	}

	/* Nested stream_select: handler readiness methods recurse into stream_select. */
	if (raidkon_unified_stream_select_depth_active()) {
		return;
	}

	if (!raidkon_unified_instanceof(raidkon_unified_stream_handler(data), RAIDKON_STREAM_INTERFACE)) {
		return;
	}

	if (!raidkon_unified_poll_pipe_ensure(data)) {
		return;
	}

	readable = raidkon_unified_handler_bool(data, "isReadableForSelect");
	writable = raidkon_unified_handler_bool(data, "isWritableForSelect");
	except = raidkon_unified_handler_bool(data, "isExceptForSelect");

	if (use_write_end) {
		if (writable) {
			raidkon_unified_poll_pipe_drain(data->poll_r);
		} else {
			raidkon_unified_poll_pipe_fill(data->poll_r, data->poll_w);
		}
		return;
	}

	if (readable || except) {
		if (!raidkon_unified_poll_pipe_has_pending(data->poll_r)) {
			raidkon_unified_poll_pipe_signal(data->poll_w);
		}
	} else {
		raidkon_unified_poll_pipe_drain(data->poll_r);
	}
}

static void raidkon_unified_stream_data_free(raidkon_unified_stream_data *data)
{
	if (!data) {
		return;
	}

	raidkon_unified_poll_pipe_close(data);

	if (Z_TYPE(data->handler) != IS_UNDEF) {
		zval_ptr_dtor(&data->handler);
		ZVAL_UNDEF(&data->handler);
	}

	efree(data);
}

static raidkon_unified_stream_data *raidkon_unified_stream_data_from(php_stream *stream)
{
	return (raidkon_unified_stream_data *) stream->abstract;
}

bool raidkon_unified_stream_has_raidkon_data(php_stream *stream)
{
	if (!stream || !stream->abstract) {
		return 0;
	}

	return raidkon_unified_stream_data_from(stream) != NULL;
}

typedef struct {
	php_stream *stream;
} raidkon_endpoint_poll_entry;

static HashTable raidkon_endpoint_poll_registry;
static bool raidkon_endpoint_poll_registry_inited;

typedef void (*rcg_register_endpoint_poll_wake_fn)(int endpoint_id, int poll_w_fd);
typedef void (*rcg_unregister_endpoint_poll_wake_fn)(int endpoint_id);

static void raidkon_unified_stream_hook_endpoint_poll_wake(int endpoint_id, int poll_w_fd)
{
	static rcg_register_endpoint_poll_wake_fn register_fn = NULL;
	static int resolved = 0;

	if (endpoint_id <= 0 || poll_w_fd < 0) {
		return;
	}

	if (!resolved) {
		register_fn = (rcg_register_endpoint_poll_wake_fn) dlsym(
			RTLD_DEFAULT,
			"rcg_embed_register_endpoint_poll_wake"
		);
		resolved = 1;
	}

	if (register_fn) {
		register_fn(endpoint_id, poll_w_fd);
	}
}

static void raidkon_unified_stream_hook_endpoint_poll_wake_unregister(int endpoint_id)
{
	static rcg_unregister_endpoint_poll_wake_fn unregister_fn = NULL;
	static int resolved = 0;

	if (endpoint_id <= 0) {
		return;
	}

	if (!resolved) {
		unregister_fn = (rcg_unregister_endpoint_poll_wake_fn) dlsym(
			RTLD_DEFAULT,
			"rcg_embed_unregister_endpoint_poll_wake"
		);
		resolved = 1;
	}

	if (unregister_fn) {
		unregister_fn(endpoint_id);
	}
}

static void raidkon_endpoint_poll_entry_dtor(zval *zv)
{
	efree(Z_PTR_P(zv));
}

static void raidkon_endpoint_poll_registry_init(void)
{
	if (raidkon_endpoint_poll_registry_inited) {
		return;
	}

	zend_hash_init(
		&raidkon_endpoint_poll_registry,
		8,
		NULL,
		raidkon_endpoint_poll_entry_dtor,
		0
	);
	raidkon_endpoint_poll_registry_inited = 1;
}

void raidkon_unified_stream_register_endpoint_poll(int endpoint_id, php_stream *stream)
{
	raidkon_endpoint_poll_entry *entry;
	raidkon_unified_stream_data *data;
	zval zv;

	if (endpoint_id <= 0 || !stream) {
		return;
	}

	raidkon_endpoint_poll_registry_init();
	entry = ecalloc(1, sizeof(*entry));
	entry->stream = stream;
	ZVAL_PTR(&zv, entry);
	zend_hash_index_update(&raidkon_endpoint_poll_registry, (zend_ulong) endpoint_id, &zv);

	data = raidkon_unified_stream_data_from(stream);
	if (data && raidkon_unified_poll_pipe_ensure(data)) {
		raidkon_unified_stream_hook_endpoint_poll_wake(endpoint_id, data->poll_w);
	}
}

void raidkon_unified_stream_unregister_endpoint_poll(int endpoint_id)
{
	if (endpoint_id <= 0 || !raidkon_endpoint_poll_registry_inited) {
		return;
	}

	zend_hash_index_del(&raidkon_endpoint_poll_registry, (zend_ulong) endpoint_id);
	raidkon_unified_stream_hook_endpoint_poll_wake_unregister(endpoint_id);
}

void raidkon_unified_stream_signal_poll_pipe(php_stream *stream)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data || !raidkon_unified_poll_pipe_ensure(data)) {
		return;
	}

	if (!raidkon_unified_poll_pipe_has_pending(data->poll_r)) {
		raidkon_unified_poll_pipe_signal(data->poll_w);
	}
}

void raidkon_unified_stream_signal_poll_for_endpoint(int endpoint_id)
{
	raidkon_endpoint_poll_entry *entry;
	zval *zv;
	php_stream *stream;

	if (endpoint_id <= 0) {
		return;
	}

	raidkon_endpoint_poll_registry_init();
	zv = zend_hash_index_find(&raidkon_endpoint_poll_registry, (zend_ulong) endpoint_id);
	if (zv) {
		entry = Z_PTR_P(zv);
		stream = entry->stream;
		if (stream) {
			raidkon_unified_stream_signal_poll_pipe(stream);
		}
	}

	raidkon_unified_embed_proc_pipe_signal_poll_for_endpoint(endpoint_id);
}

void raidkon_unified_stream_signal_registered_endpoint_polls(void)
{
	zend_ulong endpoint_id;
	zval *zv;

	if (!raidkon_endpoint_poll_registry_inited) {
		return;
	}

	ZEND_HASH_FOREACH_NUM_KEY_VAL(&raidkon_endpoint_poll_registry, endpoint_id, zv) {
		raidkon_endpoint_poll_entry *entry = Z_PTR_P(zv);

		if (entry && entry->stream) {
			raidkon_unified_stream_signal_poll_pipe(entry->stream);
		}
	} ZEND_HASH_FOREACH_END();
}

typedef int (*rcg_embed_global_poll_wake_r_fd_fn)(void);

static int raidkon_unified_blocking_wait_global_wake_fd(void)
{
	static rcg_embed_global_poll_wake_r_fd_fn fn = NULL;
	static int resolved = 0;

	if (!resolved) {
		fn = (rcg_embed_global_poll_wake_r_fd_fn) dlsym(RTLD_DEFAULT, "rcg_embed_global_poll_wake_r_fd");
		resolved = 1;
	}

	return fn ? fn() : -1;
}

static bool raidkon_h01_p1_diag_enabled(void)
{
	const char *diag = getenv("RCG_EMBED_PROC_DIAG");

	return diag != NULL && strcmp(diag, "1") == 0;
}

static size_t raidkon_unified_blocking_wait_drain_poll_r(int fd)
{
	char buf[64];
	int flags;
	size_t drained = 0;

	if (fd < 0) {
		return 0;
	}

	if (raidkon_h01_p1_diag_enabled()) {
		flags = fcntl(fd, F_GETFL, 0);
		fprintf(
			stderr,
			"[H01-P1] drain_poll_r enter fd=%d fcntl_flags=0x%x nonblock=%d\n",
			fd,
			flags,
			flags != -1 && (flags & O_NONBLOCK)
		);
		fflush(stderr);
	}

	for (;;) {
		ssize_t n = read(fd, buf, sizeof(buf));
		if (n < 0) {
			if (errno == EINTR) {
				continue;
			}
			if (errno == EAGAIN || errno == EWOULDBLOCK) {
				break;
			}
		}
		if (n <= 0) {
			break;
		}
		drained += (size_t) n;
	}

	if (raidkon_h01_p1_diag_enabled()) {
		fprintf(stderr, "[H01-P1] drain_poll_r exit fd=%d\n", fd);
		fflush(stderr);
	}
	return drained;
}

static bool raidkon_unified_poll_revents_require_eviction(short revents)
{
	return (revents & (POLLHUP | POLLERR | POLLNVAL)) != 0;
}

static unsigned long raidkon_h01_hup_evict_count;

int raidkon_unified_stream_blocking_wait_registered_polls(int timeout_ms)
{
	struct pollfd pfds[96];
	zend_ulong endpoint_ids[96];
	int nfds = 0;
	zend_ulong endpoint_id;
	zval *zv;
	int global_wake_fd;
	int poll_result;

	if (timeout_ms <= 0) {
		timeout_ms = 1;
	}

	raidkon_endpoint_poll_registry_init();
	raidkon_unified_stream_signal_registered_endpoint_polls();

	ZEND_HASH_FOREACH_NUM_KEY_VAL(&raidkon_endpoint_poll_registry, endpoint_id, zv) {
		raidkon_endpoint_poll_entry *entry = Z_PTR_P(zv);
		php_stream *stream;
		raidkon_unified_stream_data *data;
		int wake_fd;

		if (!entry || !entry->stream || nfds >= 96) {
			continue;
		}

		stream = entry->stream;
		data = raidkon_unified_stream_data_from(stream);
		if (!data || !raidkon_unified_poll_pipe_ensure(data)) {
			continue;
		}

		wake_fd = data->poll_r;
		if (wake_fd < 0) {
			continue;
		}

		pfds[nfds].fd = wake_fd;
		pfds[nfds].events = POLLIN;
		pfds[nfds].revents = 0;
		endpoint_ids[nfds] = endpoint_id;
		nfds++;
	} ZEND_HASH_FOREACH_END();

	global_wake_fd = raidkon_unified_blocking_wait_global_wake_fd();
	if (global_wake_fd >= 0 && nfds < 96) {
		pfds[nfds].fd = global_wake_fd;
		pfds[nfds].events = POLLIN;
		pfds[nfds].revents = 0;
		endpoint_ids[nfds] = 0;
		nfds++;
	}

	if (raidkon_h01_p1_diag_enabled()) {
		int registry_size = raidkon_endpoint_poll_registry_inited
			? (int) zend_hash_num_elements(&raidkon_endpoint_poll_registry)
			: 0;
		int i;

		fprintf(
			stderr,
			"[H01-P1] blocking_wait_tick nfds=%d registry_size=%d global_wake_fd=%d timeout_ms=%d\n",
			nfds,
			registry_size,
			global_wake_fd,
			timeout_ms
		);
		for (i = 0; i < nfds; i++) {
			int fd_flags = fcntl(pfds[i].fd, F_GETFL, 0);

			fprintf(
				stderr,
				"[H01-P1] pfds[%d] fd=%d events=0x%x fcntl_flags=0x%x nonblock=%d is_global_wake=%d\n",
				i,
				pfds[i].fd,
				pfds[i].events,
				fd_flags,
				fd_flags != -1 && (fd_flags & O_NONBLOCK),
				global_wake_fd >= 0 && pfds[i].fd == global_wake_fd
			);
		}
		fflush(stderr);
	}

	if (nfds == 0) {
		(void) poll(NULL, 0, timeout_ms);

		return 0;
	}

	for (;;) {
		poll_result = poll(pfds, (nfds_t) nfds, timeout_ms);
		if (poll_result >= 0) {
			break;
		}
		if (errno != EINTR) {
			return -1;
		}
	}

	if (poll_result > 0) {
		int i;

		for (i = 0; i < nfds; i++) {
			bool evict = raidkon_unified_poll_revents_require_eviction(pfds[i].revents);
			size_t drained = 0;

			if (pfds[i].revents & POLLIN) {
				drained = raidkon_unified_blocking_wait_drain_poll_r(pfds[i].fd);
			} else if (evict) {
				if (raidkon_h01_p1_diag_enabled()) {
					fprintf(
						stderr,
						"[H01-G-a] drain on error revents=0x%x fd=%d\n",
						pfds[i].revents,
						pfds[i].fd
					);
					fflush(stderr);
				}
				drained = raidkon_unified_blocking_wait_drain_poll_r(pfds[i].fd);
			}

			/*
			 * HUP may accompany readable bytes: drain first, then evict.
			 * endpoint_id==0 is the process-global wake fd, not registry state.
			 */
			if (evict && endpoint_ids[i] != 0) {
				unsigned int registry_before =
					(unsigned int) zend_hash_num_elements(&raidkon_endpoint_poll_registry);

				raidkon_h01_hup_evict_count++;
				raidkon_unified_stream_unregister_endpoint_poll((int) endpoint_ids[i]);
				if (raidkon_h01_p1_diag_enabled()) {
					fprintf(
						stderr,
						"[H01-EVICT] HUP_EVICT endpoint_id=%lu fd=%d revents=0x%x drained_bytes=%zu registry_before=%u registry_after=%u total=%lu\n",
						(unsigned long) endpoint_ids[i],
						pfds[i].fd,
						pfds[i].revents,
						drained,
						registry_before,
						(unsigned int) zend_hash_num_elements(&raidkon_endpoint_poll_registry),
						raidkon_h01_hup_evict_count
					);
					fflush(stderr);
				}
			}
		}
	}

	return poll_result > 0 ? 1 : 0;
}

int raidkon_unified_stream_select_wake_poll_fd(php_stream *stream)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return -1;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data || !raidkon_unified_poll_pipe_ensure(data)) {
		return -1;
	}

	return data->poll_r;
}

static int raidkon_unified_io_stream_ops_stat(php_stream *stream, php_stream_statbuf *ssb){
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	php_stream *native;
	zval retval;

	if (!data || !raidkon_unified_stream_handler(data) || !ssb) {
		return -1;
	}

	native = raidkon_unified_resource_stream_native_php_stream(raidkon_unified_stream_handler(data));
	if (native) {
		return php_stream_stat(native, ssb);
	}

	if (!raidkon_unified_instanceof(raidkon_unified_stream_handler(data), RAIDKON_STREAM_INTERFACE)) {
		return -1;
	}

	if (!raidkon_unified_stream_invoke(data, "getStat", &retval, 0, NULL, NULL)) {
		return -1;
	}

	if (!raidkon_unified_stat_info_to_stream_statbuf(&retval, ssb)) {
		zval_ptr_dtor(&retval);
		return -1;
	}

	zval_ptr_dtor(&retval);

	return 0;
}

static bool raidkon_unified_stream_handler_is_embed_os_proc_pipe(raidkon_unified_stream_data *data);

static int raidkon_unified_stream_ops_cast(php_stream *stream, int castas, void **ret)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	int cast_flags = castas & ~PHP_STREAM_CAST_MASK;
	bool use_write_end;
	php_socket_t fd;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return FAILURE;
	}

	switch (cast_flags) {
		case PHP_STREAM_AS_FD_FOR_SELECT:
		case PHP_STREAM_AS_FD:
		case PHP_STREAM_AS_SOCKETD:
			break;
		default:
			return FAILURE;
	}

	if (cast_flags != PHP_STREAM_AS_FD_FOR_SELECT) {
		return FAILURE;
	}

	if (data->kind != RAIDKON_UNIFIED_KIND_IO && data->kind != RAIDKON_UNIFIED_KIND_SOCKET) {
		return FAILURE;
	}

	if (!raidkon_unified_instanceof(raidkon_unified_stream_handler(data), RAIDKON_STREAM_INTERFACE)) {
		return FAILURE;
	}

	if (raidkon_unified_stream_handler(data)) {
		int native_fd = raidkon_unified_resource_stream_native_select_fd(raidkon_unified_stream_handler(data));

		if (native_fd >= 0) {
			/* PHP_STREAM_CAST_RELEASE: поток становится недействительным, а fd
			 * передаётся вызывающему. Здесь это означает, что владение native
			 * fd уходит к ядру PHP — дублировать и закрывать его нам не нужно,
			 * достаточно вернуть fd как есть.
			 *
			 * Без обработки RELEASE ядро считало поток «всё ещё владеющим» fd
			 * и делало dup() для select, оставляя копию себе: замер strace на
			 * воркере дал dup(18)=21 и dup(20)=22 на каждый proc_open, из них
			 * fd 20 и 21 не закрывались ни разу за весь прогон. Дубликаты
			 * держали write-конец пайпа открытым, читатель не получал EOF и
			 * ждал секунду на каждом чтении — из-за этого
			 * SystemNodeProviderTest шёл 414 с вместо 3. */
			if (ret) {
				*(php_socket_t *) ret = (php_socket_t) native_fd;
			}
			return SUCCESS;
		}
	}

	use_write_end = raidkon_unified_handler_bool(data, "isWritableForSelect")
		&& !raidkon_unified_handler_bool(data, "isReadableForSelect");

	/* Embed-пайп не отдаёт fd наружу.
	 *
	 * Раньше здесь создавалась poll-пара и её конец возвращался ядру PHP как
	 * fd для select. Ядро дублировало его (dup) и оставляло копию себе: замер
	 * strace на воркере дал dup(18)=21 и dup(20)=22 на каждый proc_open, при
	 * этом close(20)=0 и close(21)=0 за весь прогон. Дубликаты write-конца
	 * держали пайп открытым, читатель не получал EOF и ждал секунду на
	 * каждом чтении — SystemNodeProviderTest шёл 414 с вместо 3.
	 *
	 * Embed-пайп живёт через мост (EmbedBridge), а готовность определяется
	 * методами обработчика, поэтому fd ему не нужен: сообщаем FAILURE, и ядро
	 * опрашивает поток через set_option/read, не заводя дескриптор. */
	if (raidkon_unified_stream_handler_is_embed_os_proc_pipe(data)) {
		return FAILURE;
	}

	raidkon_unified_poll_pipe_sync(data, use_write_end);

	if (!raidkon_unified_poll_pipe_ensure(data)) {
		return FAILURE;
	}

	fd = (php_socket_t) (use_write_end ? data->poll_w : data->poll_r);
	if (ret) {
		*(php_socket_t *) ret = fd;
	}

	return SUCCESS;
}

static bool raidkon_unified_stream_is_embed_host_env(void);
static bool raidkon_unified_stream_handler_is_embed_os_proc_pipe(raidkon_unified_stream_data *data);

static bool raidkon_unified_stream_ops_should_close_handler(
	raidkon_unified_stream_data *data,
	php_stream *stream,
	int closefor
)
{
	zend_object *handler;

	if (closefor == 0 || !data || !raidkon_unified_stream_handler(data)) {
		return 0;
	}

	handler = raidkon_unified_stream_handler(data);
	if (raidkon_unified_resource_stream_resolve_handler(handler)) {
		if (raidkon_unified_stream_handler_is_embed_os_proc_pipe(data)) {
			return 0;
		}

		/* ResourceStream proc pipe: explicit fclose (closefor!=0) must fclose native rs.
		 * Ephemeral detach / refcount drop without close is closefor=0 or NO_RSCR_DTOR_CLOSE. */
		return 1;
	}

	return raidkon_unified_handler_bool(data, "shouldCloseHandlerWhenResourceCloses");
}

static bool raidkon_unified_stream_handler_is_embed_os_proc_pipe(raidkon_unified_stream_data *data);

bool raidkon_unified_stream_is_embed_os_proc_pipe_stream(php_stream *stream)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);

	return data && raidkon_unified_stream_handler_is_embed_os_proc_pipe(data);
}

static int raidkon_unified_stream_ops_close(php_stream *stream, int closefor)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	zval retval;
	zend_object *handler_obj;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return 0;
	}

	handler_obj = raidkon_unified_stream_handler(data);

	/* Ephemeral wrapper detach (closefor=0): keep php_stream, handler, and unified cache. */
	if (closefor == 0) {
		/* Но poll-пару закрываем и здесь.
		 *
		 * PHP зовёт ops_close с closefor=0 при detach/prune обёртки, и это
		 * происходит на каждый proc_open-пайп. poll-пара — два fd из pipe(),
		 * созданные в raidkon_unified_poll_pipe_ensure для stream_select.
		 * Если их не закрыть, они живут до конца процесса: замер в воркере
		 * дал 12 → 23 → 32 → 41 fd по трём jobs, то есть ~9 fd на proc_open.
		 * Дубликаты write-конца держали пайп открытым, читатель не получал
		 * EOF и ждал секунду на каждом чтении: PHPUnit запускает тесты с
		 * @runInSeparateProcess через proc_open и читает stdout до EOF,
		 * из-за чего SystemNodeProviderTest шёл 414 с вместо 3.
		 *
		 * Закрываем только пару, не освобождая data: сама структура ещё
		 * нужна потоку, а raidkon_unified_poll_pipe_close идемпотентен
		 * (после закрытия поля становятся POLL_INVALID). */
		raidkon_unified_poll_pipe_close(data);
		return 0;
	}

	if (raidkon_unified_stream_handler_is_embed_os_proc_pipe(data)) {
		zend_object *resolved = raidkon_unified_resource_stream_resolve_handler(handler_obj);

		if (resolved) {
			raidkon_unified_resource_stream_mark_embed_proc_user_closed(resolved);
		}
		raidkon_unified_stream_forget_cached_unified(handler_obj, stream);

		/* Снимаем регистрацию endpoint и освобождаем данные потока.
		 *
		 * Раньше функция возвращала 0, не вызвав ни unregister, ни
		 * raidkon_unified_stream_data_free. Следствие: poll-пара (два fd из
		 * pipe()) оставалась открытой, а в Go-мосте запись endpoint'а в
		 * endpointPollWakeW (os.NewFile поверх того же poll_w) жила до
		 * shutdown. Замер в воркере: каждый proc_open добавлял ~9 fd, которые
		 * не освобождались ни fclose, ни proc_close — 12 → 23 → 32 → 41 по
		 * jobs. Дубликаты write-конца держали пайп открытым, поэтому читатель
		 * не получал EOF и ждал секунду на каждом чтении: PHPUnit запускает
		 * тесты с @runInSeparateProcess через proc_open и читает stdout до
		 * EOF, из-за чего SystemNodeProviderTest шёл 414 с вместо 3.
		 *
		 * Хендлер не закрываем: это embed-пайп, его жизнью управляет мост. */
		{
			zval endpoint_ret;

			if (zend_hash_str_exists(
				&handler_obj->ce->function_table,
				"getEmbedBridgeEndpointId",
				sizeof("getEmbedBridgeEndpointId") - 1
			)) {
				zend_call_method(
					handler_obj,
					handler_obj->ce,
					NULL,
					"getEmbedBridgeEndpointId",
					sizeof("getEmbedBridgeEndpointId") - 1,
					&endpoint_ret,
					0,
					NULL,
					NULL
				);
				if (Z_TYPE(endpoint_ret) == IS_LONG && Z_LVAL(endpoint_ret) > 0) {
					raidkon_unified_stream_unregister_endpoint_poll((int) Z_LVAL(endpoint_ret));
				}
				zval_ptr_dtor(&endpoint_ret);
			}
		}

		raidkon_unified_stream_data_free(data);
		stream->abstract = NULL;

		return 0;
	}

	{
		zval endpoint_ret;

		if (zend_hash_str_exists(
			&handler_obj->ce->function_table,
			"getEmbedBridgeEndpointId",
			sizeof("getEmbedBridgeEndpointId") - 1
		)) {
			zend_call_method(
				handler_obj,
				handler_obj->ce,
				NULL,
				"getEmbedBridgeEndpointId",
				sizeof("getEmbedBridgeEndpointId") - 1,
				&endpoint_ret,
				0,
				NULL,
				NULL
			);
			if (Z_TYPE(endpoint_ret) == IS_LONG && Z_LVAL(endpoint_ret) > 0) {
				raidkon_unified_stream_unregister_endpoint_poll((int) Z_LVAL(endpoint_ret));
			}
			zval_ptr_dtor(&endpoint_ret);
		}
	}

	/* Detach cache before handler close; skip dtor when this php_stream is the cached wrapper. */
	raidkon_unified_stream_forget_cached_unified(handler_obj, stream);

	if (raidkon_unified_stream_ops_should_close_handler(data, stream, closefor)) {
		raidkon_unified_stream_invoke(data, "close", &retval, 0, NULL, NULL);
		zval_ptr_dtor(&retval);
	}

	raidkon_unified_stream_data_free(data);
	stream->abstract = NULL;

	return 0;
}

static ssize_t raidkon_unified_io_stream_ops_read(php_stream *stream, char *buf, size_t count)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	php_stream *native;
	zval retval, arg;
	ssize_t nbytes;
	zval eof_retval;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return -1;
	}

	native = raidkon_unified_resource_stream_native_php_stream(raidkon_unified_stream_handler(data));
	if (native) {
		if (raidkon_unified_stream_is_native_backed_proc_pipe(stream)) {
			int was_blocking = 1;
			bool embed_proc_pipe = raidkon_unified_stream_is_embed_os_proc_pipe_stream(stream);
			/*
			 * Окно ожидания первого чтения больше.
			 *
			 * Замер: подпроцесс с зашифрованным телом отвечает, но ответ
			 * доезжает до pipe позже секунды. Читатель, у которого окно
			 * ровно 1 с, возвращал 0 байт, а php_stream_copy_to_mem
			 * (основа stream_get_contents) трактует 0 как конец потока —
			 * родитель получал пустой stdout при живом ребёнке. Повторное
			 * чтение через 200 мс данные находило (3 случая из 20),
			 * то есть данные не терялись, а приходили позже.
			 *
			 * Догоняющие чтения остаются с окном 1 с: поток уже отдал всё,
			 * что должен, и ждать на каждом EOF незачем.
			 */
			time_t wait_secs = (embed_proc_pipe && stream->position == 0) ? 2 : 1;
			time_t deadline = time(NULL) + wait_secs;

			php_stream_set_option(native, PHP_STREAM_OPTION_BLOCKING, 0, &was_blocking);
			raidkon_unified_stream_ops_maybe_pump_embed_proc_pipes_on_read(stream);
			nbytes = php_stream_read(native, buf, count);

			/* Цикл ожидания нужен ТОЛЬКО для embed-пайпов: там данные
			 * доставляет релей асинхронно, и неблокирующее чтение может
			 * вернуть 0 раньше, чем они доедут.
			 *
			 * Для обычного proc_open (не embed) этот цикл был чистым
			 * ожиданием: после того как процесс отдал вывод, следующий
			 * read возвращал 0 без eof (ребёнок ещё не пожат), и читатель
			 * крутил time(NULL) < deadline целую секунду. Замер:
			 * proc_open('echo x') + stream_get_contents — 1.01 с, из них
			 * на open приходилось 0.002 с. PHPUnit запускает каждый тест
			 * с @runInSeparateProcess через proc_open, поэтому
			 * SystemNodeProviderTest (15 таких тестов) шёл 414 с вместо 3,
			 * и весь ramsey-uuid не укладывался в лимит.
			 *
			 * Для не-embed сразу переходим к блокирующему чтению ниже: оно
			 * вернётся либо с данными, либо с eof, без искусственной паузы. */
			while (embed_proc_pipe && nbytes == 0 && !native->eof && time(NULL) < deadline) {
				if (raidkon_unified_native_pipe_poll_eof(native)) {
					native->eof = 1;
					stream->eof = 1;
					break;
				}
				raidkon_unified_stream_embed_deliver_deferred_on_stdout_read();
				{
					time_t now = time(NULL);
					int remaining_ms;

					if (now >= deadline) {
						break;
					}
					remaining_ms = (int) ((deadline - now) * 1000);
					if (remaining_ms <= 0) {
						remaining_ms = 1;
					}
					(void) raidkon_unified_stream_blocking_wait_registered_polls(remaining_ms);
				}
				nbytes = php_stream_read(native, buf, count);
				if (nbytes == 0 && php_stream_eof(native)) {
					break;
				}
				if (nbytes == 0 && raidkon_unified_native_pipe_poll_eof(native)) {
					native->eof = 1;
					stream->eof = 1;
					break;
				}
			}
			/* Embed relay EOF: non-blocking read may return 0 without eof after relay close. */
			if (nbytes == 0 && !native->eof && embed_proc_pipe
				&& raidkon_unified_native_pipe_poll_eof(native)) {
				native->eof = 1;
				stream->eof = 1;
			} else if (nbytes == 0 && !native->eof && was_blocking && !embed_proc_pipe) {
				/* Обычный proc_open: 0 байт при закрытом пайпе означает конец
				 * данных. Повторное БЛОКИРУЮЩЕЕ чтение здесь ждало секунду на
				 * каждом EOF: замер proc_open('echo x') + два fread давал
				 * 1.0046 с на втором чтении, хотя процесс уже завершился
				 * (proc_get_status: running=0). PHPUnit запускает каждый тест
				 * с @runInSeparateProcess через proc_open и читает stdout до
				 * EOF, поэтому SystemNodeProviderTest (15 таких тестов) шёл
				 * 414 с вместо 3, и ramsey-uuid не укладывался в лимит.
				 *
				 * Проверяем EOF по poll на самом fd: если пайп закрыт и данных
				 * не осталось, помечаем поток завершённым и отдаём 0 сразу. */
				if (raidkon_unified_native_pipe_poll_eof(native)) {
					native->eof = 1;
					stream->eof = 1;
				}
			}
			if (was_blocking) {
				php_stream_set_option(native, PHP_STREAM_OPTION_BLOCKING, 1, NULL);
			}
		} else {
			raidkon_unified_stream_ops_maybe_pump_embed_proc_pipes_on_read(stream);
			nbytes = php_stream_read(native, buf, count);
		}
		if (nbytes > 0) {
			stream->position += (zend_off_t) nbytes;
		} else if (nbytes == 0) {
			stream->eof = native->eof;
		}
		return nbytes;
	}

	if (!raidkon_unified_handler_bool(data, "isReadable")) {
		return -1;
	}

	ZVAL_LONG(&arg, (zend_long) count);
	if (!raidkon_unified_stream_invoke(data, "read", &retval, 1, &arg, NULL)) {
		return -1;
	}

	if (Z_TYPE(retval) != IS_STRING) {
		zval_ptr_dtor(&retval);
		return -1;
	}

	nbytes = (ssize_t) Z_STRLEN(retval);
	if (nbytes > (ssize_t) count) {
		nbytes = (ssize_t) count;
	}
	if (nbytes > 0) {
		memcpy(buf, Z_STRVAL(retval), (size_t) nbytes);
		stream->position += (zend_off_t) nbytes;
	}
	zval_ptr_dtor(&retval);

	if (nbytes == 0 && raidkon_unified_stream_invoke(data, "eof", &eof_retval, 0, NULL, NULL)) {
		if (Z_TYPE(eof_retval) == IS_TRUE) {
			stream->eof = 1;
		}
		zval_ptr_dtor(&eof_retval);
	}

	return nbytes;
}

static ssize_t raidkon_unified_io_stream_ops_write(php_stream *stream, const char *buf, size_t count)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	php_stream *native;
	zval retval, arg;
	zend_string *chunk;
	ssize_t nbytes;
	zend_object *handler_obj;
	zend_object *resolved;
	bool proxy_chain;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return -1;
	}

	handler_obj = raidkon_unified_stream_handler(data);
	resolved = raidkon_unified_resource_stream_resolve_handler(handler_obj);
	proxy_chain = handler_obj && resolved && handler_obj != resolved;

	/* ProxyNativeStream/ProxyStream: native fast path skips onWrite inject hooks. */
	if (proxy_chain) {
		native = NULL;
	} else {
		native = raidkon_unified_resource_stream_native_php_stream(
			resolved ? resolved : handler_obj
		);
	}
	if (native) {
		nbytes = php_stream_write(native, buf, count);
		if (nbytes > 0) {
			stream->position += (zend_off_t) nbytes;
			if (getenv("RCG_EMBED_PROC_DIAG") && strcmp(getenv("RCG_EMBED_PROC_DIAG"), "1") == 0
				&& raidkon_unified_stream_is_native_backed_proc_pipe(stream)) {
				fprintf(stderr, "[embed] proc pipe native write nbytes=%zd\n", nbytes);
				fflush(stderr);
			}
			if (getenv("RCG_EMBED_PROC_DISABLE_WRITE_PUMP") == NULL) {
				raidkon_unified_stream_ops_maybe_pump_embed_proc_pipes_on_write(stream);
			}
		}
		return nbytes;
	}

	if (!raidkon_unified_handler_bool(data, "isWritable")) {
		return -1;
	}

	chunk = zend_string_init(buf, count, 0);
	ZVAL_STR(&arg, chunk);
	if (!raidkon_unified_stream_invoke(data, "write", &retval, 1, &arg, NULL)) {
		zend_string_release(chunk);
		return -1;
	}
	zend_string_release(chunk);

	if (Z_TYPE(retval) != IS_LONG) {
		zval_ptr_dtor(&retval);
		return -1;
	}

	nbytes = (ssize_t) Z_LVAL(retval);
	zval_ptr_dtor(&retval);
	if (nbytes > 0) {
		stream->position += (zend_off_t) nbytes;
		stream->flags |= PHP_STREAM_FLAG_WAS_WRITTEN;
		if (getenv("RCG_EMBED_PROC_DISABLE_WRITE_PUMP") == NULL) {
			raidkon_unified_stream_ops_maybe_pump_embed_proc_pipes_on_write(stream);
		}
	}

	return nbytes;
}

static int raidkon_unified_io_stream_ops_flush(php_stream *stream)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	zval retval;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return -1;
	}

	if (!raidkon_unified_stream_invoke(data, "flush", &retval, 0, NULL, NULL)) {
		return -1;
	}
	zval_ptr_dtor(&retval);

	return 0;
}

static int raidkon_unified_io_stream_ops_seek(
	php_stream *stream,
	zend_off_t offset,
	int whence,
	zend_off_t *newoffset
)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	zval seek_retval, offset_arg, whence_arg;
	zend_long position;

	if (!data || !raidkon_unified_stream_handler(data) || !raidkon_unified_handler_bool(data, "isSeekable")) {
		return -1;
	}

	ZVAL_LONG(&offset_arg, (zend_long) offset);
	ZVAL_LONG(&whence_arg, (zend_long) whence);
	if (!raidkon_unified_stream_invoke(data, "seek", &seek_retval, 2, &offset_arg, &whence_arg)) {
		return -1;
	}
	if (Z_TYPE(seek_retval) != IS_LONG) {
		zval_ptr_dtor(&seek_retval);
		return -1;
	}

	position = Z_LVAL(seek_retval);
	if (position < 0) {
		zval_ptr_dtor(&seek_retval);
		return -1;
	}
	zval_ptr_dtor(&seek_retval);
	stream->position = position;
	if (newoffset) {
		*newoffset = position;
	}

	return 0;
}

static int raidkon_unified_io_stream_ops_set_option(
	php_stream *stream,
	int option,
	int value,
	void *ptrparam
)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	struct timeval *tv;
	php_stream_xport_crypto_param *crypto_param;
	zval arg1, arg2, retval;
	int seconds;
	int microseconds;
	bool lock_ok;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return PHP_STREAM_OPTION_RETURN_ERR;
	}

	switch (option) {
		case PHP_STREAM_OPTION_CHECK_LIVENESS:
			if (raidkon_unified_handler_bool(data, "eof")) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			return PHP_STREAM_OPTION_RETURN_OK;
		case PHP_STREAM_OPTION_BLOCKING:
			ZVAL_BOOL(&arg1, value != 0);
			if (!raidkon_unified_stream_invoke(data, "setBlocking", &retval, 1, &arg1, NULL)) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			zval_ptr_dtor(&retval);
			return PHP_STREAM_OPTION_RETURN_OK;
		case PHP_STREAM_OPTION_READ_TIMEOUT:
			if (ptrparam) {
				tv = (struct timeval *) ptrparam;
				seconds = (int) tv->tv_sec;
				microseconds = (int) tv->tv_usec;
			} else {
				seconds = value;
				microseconds = 0;
			}
			ZVAL_LONG(&arg1, seconds);
			ZVAL_LONG(&arg2, microseconds);
			if (!raidkon_unified_stream_invoke(data, "setReadTimeout", &retval, 2, &arg1, &arg2)) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			zval_ptr_dtor(&retval);
			return PHP_STREAM_OPTION_RETURN_OK;
		case PHP_STREAM_OPTION_SET_CHUNK_SIZE:
			ZVAL_LONG(&arg1, value);
			if (!raidkon_unified_stream_invoke(data, "setChunkSize", &retval, 1, &arg1, NULL)) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			zval_ptr_dtor(&retval);
			return PHP_STREAM_OPTION_RETURN_OK;
		case PHP_STREAM_OPTION_READ_BUFFER:
			ZVAL_LONG(&arg1, value);
			if (!raidkon_unified_stream_invoke(data, "setReadBuffer", &retval, 1, &arg1, NULL)) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			zval_ptr_dtor(&retval);
			return PHP_STREAM_OPTION_RETURN_OK;
		case PHP_STREAM_OPTION_WRITE_BUFFER:
			ZVAL_LONG(&arg1, value);
			if (!raidkon_unified_stream_invoke(data, "setWriteBuffer", &retval, 1, &arg1, NULL)) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			zval_ptr_dtor(&retval);
			return PHP_STREAM_OPTION_RETURN_OK;
		case PHP_STREAM_OPTION_LOCKING:
			if (value == PHP_STREAM_LOCK_SUPPORTED) {
				return raidkon_unified_handler_bool(data, "supportsLock")
					? PHP_STREAM_OPTION_RETURN_OK
					: PHP_STREAM_OPTION_RETURN_NOTIMPL;
			}
			ZVAL_LONG(&arg1, value);
			if (!raidkon_unified_stream_invoke(data, "lock", &retval, 1, &arg1, NULL)) {
				return PHP_STREAM_OPTION_RETURN_ERR;
			}
			lock_ok = Z_TYPE(retval) == IS_TRUE;
			zval_ptr_dtor(&retval);
			return lock_ok ? PHP_STREAM_OPTION_RETURN_OK : PHP_STREAM_OPTION_RETURN_ERR;
		case PHP_STREAM_OPTION_CRYPTO_API:
			if (data->kind != RAIDKON_UNIFIED_KIND_SOCKET || !ptrparam) {
				return PHP_STREAM_OPTION_RETURN_NOTIMPL;
			}
			crypto_param = (php_stream_xport_crypto_param *) ptrparam;
			if (crypto_param->op == STREAM_XPORT_CRYPTO_OP_SETUP) {
				ZVAL_BOOL(&arg1, 1);
				ZVAL_LONG(&arg2, (zend_long) crypto_param->inputs.method);
				if (!raidkon_unified_stream_invoke(data, "enableCrypto", &retval, 2, &arg1, &arg2)) {
					crypto_param->outputs.returncode = -1;
					return PHP_STREAM_OPTION_RETURN_ERR;
				}
			} else {
				ZVAL_BOOL(&arg1, crypto_param->inputs.activate != 0);
				if (!raidkon_unified_stream_invoke(data, "enableCrypto", &retval, 1, &arg1, NULL)) {
					crypto_param->outputs.returncode = -1;
					return PHP_STREAM_OPTION_RETURN_ERR;
				}
			}
			crypto_param->outputs.returncode = (Z_TYPE(retval) == IS_TRUE) ? 0 : -1;
			zval_ptr_dtor(&retval);
			return crypto_param->outputs.returncode == 0
				? PHP_STREAM_OPTION_RETURN_OK
				: PHP_STREAM_OPTION_RETURN_ERR;
		default:
			return PHP_STREAM_OPTION_RETURN_NOTIMPL;
	}
}

static ssize_t raidkon_unified_directory_ops_read(php_stream *stream, char *buf, size_t count)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	php_stream_dirent *ent = (php_stream_dirent *) buf;
	zval retval;
	size_t len;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return -1;
	}

	if (count != sizeof(php_stream_dirent)) {
		return -1;
	}

	if (!raidkon_unified_stream_invoke(data, "readEntry", &retval, 0, NULL, NULL)) {
		return -1;
	}

	if (Z_TYPE(retval) == IS_FALSE) {
		zval_ptr_dtor(&retval);
		stream->eof = 1;
		return 0;
	}

	if (Z_TYPE(retval) != IS_STRING) {
		zval_ptr_dtor(&retval);
		return -1;
	}

	len = Z_STRLEN(retval);
	if (len >= sizeof(ent->d_name)) {
		zval_ptr_dtor(&retval);
		return -1;
	}

	memcpy(ent->d_name, Z_STRVAL(retval), len + 1);
	ent->d_type = DT_UNKNOWN;
	zval_ptr_dtor(&retval);

	return (ssize_t) sizeof(php_stream_dirent);
}

static int raidkon_unified_directory_ops_seek(
	php_stream *stream,
	zend_off_t offset,
	int whence,
	zend_off_t *newoffset
)
{
	raidkon_unified_stream_data *data = raidkon_unified_stream_data_from(stream);
	zval retval;

	(void) newoffset;

	if (!data || !raidkon_unified_stream_handler(data)) {
		return -1;
	}

	if (offset != 0 || whence != SEEK_SET) {
		return -1;
	}

	if (!raidkon_unified_stream_invoke(data, "rewindDirectory", &retval, 0, NULL, NULL)) {
		return -1;
	}
	zval_ptr_dtor(&retval);
	stream->eof = 0;
	stream->position = 0;

	return 0;
}

static const php_stream_ops raidkon_unified_io_stream_ops_seekable = {
	raidkon_unified_io_stream_ops_write,
	raidkon_unified_io_stream_ops_read,
	raidkon_unified_stream_ops_close,
	raidkon_unified_io_stream_ops_flush,
	"raidkon unified",
	raidkon_unified_io_stream_ops_seek,
	raidkon_unified_stream_ops_cast,
	raidkon_unified_io_stream_ops_stat,
	raidkon_unified_io_stream_ops_set_option,
};

static const php_stream_ops raidkon_unified_io_stream_ops_non_seekable = {
	raidkon_unified_io_stream_ops_write,
	raidkon_unified_io_stream_ops_read,
	raidkon_unified_stream_ops_close,
	raidkon_unified_io_stream_ops_flush,
	"raidkon unified",
	NULL,
	raidkon_unified_stream_ops_cast,
	raidkon_unified_io_stream_ops_stat,
	raidkon_unified_io_stream_ops_set_option,
};

static const php_stream_ops raidkon_unified_directory_stream_ops = {
	NULL,
	raidkon_unified_directory_ops_read,
	raidkon_unified_stream_ops_close,
	NULL,
	"dir",
	raidkon_unified_directory_ops_seek,
	raidkon_unified_stream_ops_cast,
	NULL,
	NULL,
};

static bool raidkon_unified_mode_allows_read(const char *mode)
{
	const char *p;

	if (!mode) {
		return 0;
	}

	for (p = mode; *p; p++) {
		if (*p == 'r' || *p == '+') {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_unified_mode_allows_write(const char *mode)
{
	const char *p;

	if (!mode) {
		return 0;
	}

	for (p = mode; *p; p++) {
		if (*p == 'w' || *p == 'a' || *p == 'x' || *p == 'c' || *p == '+') {
			return 1;
		}
	}

	return 0;
}

static bool raidkon_unified_stream_handler_is_embed_pipe(zend_object *handler)
{
	if (!handler) {
		return 0;
	}

	/* EmbedPhpRuntimeStd* proc pipes: peekUnifiedResource, no unified cache. */
	return zend_hash_str_exists(
		&handler->ce->function_table,
		"peekUnifiedResource",
		sizeof("peekUnifiedResource") - 1
	);
}

static bool raidkon_unified_stream_is_embed_host_env(void)
{
	const char *embed = getenv("EMBED_UFSR_PATH");

	return embed && embed[0] != '\0';
}

static bool raidkon_unified_stream_handler_is_embed_os_proc_pipe(raidkon_unified_stream_data *data)
{
	if (!data || !raidkon_unified_stream_is_embed_host_env()) {
		return 0;
	}

	return raidkon_unified_stream_handler_is_embed_os_proc_pipe_object(
		raidkon_unified_stream_handler(data)
	);
}

static void raidkon_unified_stream_apply_base_state(php_stream *stream, raidkon_unified_stream_data *data)
{
	char *uri = NULL;

	stream->flags |= PHP_STREAM_FLAG_NO_BUFFER;

	if (!raidkon_unified_handler_bool(data, "shouldCloseHandlerWhenResourceCloses")) {
		/* Survive ephemeral unified wrapper refcount drops (stream_select prune). */
		if (raidkon_unified_stream_handler_is_embed_os_proc_pipe(data)) {
			/* NO_CLOSE здесь НЕ ставится.
			 *
			 * С ним PHP вообще не вызывает ops_close у потока: fclose и снятие
			 * последней ссылки проходят мимо, и освобождать poll-пару (два fd
			 * из pipe()) некому. Замер в воркере: каждый proc_open оставлял
			 * ~9 открытых fd — 12 → 23 → 32 → 41 по jobs. Дубликаты
			 * write-конца держали пайп открытым, читатель не получал EOF и
			 * ждал секунду на каждом чтении: PHPUnit запускает тесты с
			 * @runInSeparateProcess через proc_open и читает stdout до EOF,
			 * из-за чего SystemNodeProviderTest шёл 414 с вместо 3.
			 *
			 * NO_RSCR_DTOR_CLOSE оставляем: он гасит закрытие при падении
			 * refcount эфемерной обёртки, но явный fclose доходит до
			 * ops_close, где пара и освобождается. */
			stream->flags |= PHP_STREAM_FLAG_NO_RSCR_DTOR_CLOSE;
		} else if (raidkon_unified_stream_handler_is_embed_pipe(raidkon_unified_stream_handler(data))) {
			stream->flags |= PHP_STREAM_FLAG_NO_CLOSE;
		} else {
			stream->flags |= PHP_STREAM_FLAG_NO_CLOSE | PHP_STREAM_FLAG_NO_RSCR_DTOR_CLOSE;
		}
	}

	if (!raidkon_unified_stream_handler_is_embed_pipe(raidkon_unified_stream_handler(data))) {
		uri = raidkon_unified_handler_uri(data);
		if (uri) {
			if (stream->orig_path) {
				efree(stream->orig_path);
			}
			stream->orig_path = uri;
		}
	}
}

static void raidkon_unified_stream_apply_io_state(php_stream *stream, raidkon_unified_stream_data *data)
{
	zend_long chunk_size;
	zend_long read_buffer;
	zend_long write_buffer;
	int seconds;
	int microseconds;

	raidkon_unified_stream_apply_base_state(stream, data);

	/* Embed proc pipes: defer bridge CGO until after proc_open fill_pipes / worker start. */
	if (raidkon_unified_stream_handler_is_embed_pipe(raidkon_unified_stream_handler(data))) {
		return;
	}

	if (!raidkon_unified_handler_bool(data, "isSeekable")) {
		stream->flags |= PHP_STREAM_FLAG_NO_SEEK;
	}

	if (!raidkon_unified_handler_bool(data, "isBlocking")) {
		php_stream_set_option(stream, PHP_STREAM_OPTION_BLOCKING, 0, NULL);
	}

	seconds = (int) raidkon_unified_handler_long(data, "getReadTimeoutSeconds");
	microseconds = (int) raidkon_unified_handler_long(data, "getReadTimeoutMicroseconds");
	if (seconds > 0 || microseconds > 0) {
		struct timeval tv;
		tv.tv_sec = (time_t) seconds;
		tv.tv_usec = (suseconds_t) microseconds;
		php_stream_set_option(stream, PHP_STREAM_OPTION_READ_TIMEOUT, 0, &tv);
	}

	chunk_size = raidkon_unified_handler_long(data, "getChunkSize");
	if (chunk_size > 0) {
		php_stream_set_option(stream, PHP_STREAM_OPTION_SET_CHUNK_SIZE, (int) chunk_size, NULL);
	}

	read_buffer = raidkon_unified_handler_long(data, "getReadBuffer");
	if (read_buffer > 0) {
		php_stream_set_option(stream, PHP_STREAM_OPTION_READ_BUFFER, (int) read_buffer, NULL);
	}

	write_buffer = raidkon_unified_handler_long(data, "getWriteBuffer");
	if (write_buffer > 0) {
		php_stream_set_option(stream, PHP_STREAM_OPTION_WRITE_BUFFER, (int) write_buffer, NULL);
	}
}

static php_stream *raidkon_unified_stream_create_directory(raidkon_unified_stream_data *data)
{
	php_stream *stream;

	stream = php_stream_alloc(&raidkon_unified_directory_stream_ops, data, NULL, "r");
	if (!stream) {
		return NULL;
	}

	stream->flags |= PHP_STREAM_FLAG_IS_DIR;
	raidkon_unified_stream_apply_base_state(stream, data);

	return stream;
}

static php_stream *raidkon_unified_stream_create_io(raidkon_unified_stream_data *data)
{
	php_stream *stream;
	const php_stream_ops *ops;
	char *mode;
	bool readable;
	bool writable;
	zend_object *handler_obj;
	bool embed_pipe;

	handler_obj = raidkon_unified_stream_handler(data);
	embed_pipe = raidkon_unified_stream_handler_is_embed_pipe(handler_obj);

	mode = raidkon_unified_handler_mode(data);
	if (!mode) {
		return NULL;
	}

	if (embed_pipe) {
		readable = raidkon_unified_mode_allows_read(mode);
		writable = raidkon_unified_mode_allows_write(mode);
	} else {
		readable = raidkon_unified_handler_bool(data, "isReadable");
		writable = raidkon_unified_handler_bool(data, "isWritable");
	}

	if (!readable && !writable) {
		efree(mode);
		return NULL;
	}

	ops = raidkon_unified_handler_bool(data, "isSeekable")
		? &raidkon_unified_io_stream_ops_seekable
		: &raidkon_unified_io_stream_ops_non_seekable;

	stream = php_stream_alloc(ops, data, NULL, mode);
	efree(mode);
	if (!stream) {
		return NULL;
	}

	raidkon_unified_stream_apply_io_state(stream, data);

	/* poll-пара для embed-пайпов НЕ создаётся.
	 *
	 * Embed-пайп не имеет native fd: данные идут через мост (EmbedBridge), а
	 * готовность определяется методами isReadableForSelect()/isWritableForSelect()
	 * на самом обработчике. Пара из pipe() в этом случае не используется для
	 * ожидания данных, но её fd попадают в php_stream и ядро PHP дублирует их
	 * при stream_select: замер strace на воркере дал dup(18)=21 и dup(20)=22
	 * на каждый proc_open, причём fd 20 и 21 не закрывались ни разу за весь
	 * прогон (close(20)=0, close(21)=0 при close(18)=4, close(22)=3).
	 * Дубликаты write-конца держали пайп открытым, читатель не получал EOF и
	 * ждал секунду на каждом чтении — из-за этого SystemNodeProviderTest
	 * (15 тестов с @runInSeparateProcess) шёл 414 с вместо 3, и ramsey-uuid
	 * не укладывался в лимит.
	 *
	 * Готовность embed-пайпа и так считается по обработчику, поэтому пара
	 * нужна только не-embed потокам без native fd. */
	if (!embed_pipe && !data->native_backed) {
		raidkon_unified_poll_pipe_ensure(data);
	}

	return stream;
}

bool raidkon_unified_stream_is_io_selectable(php_stream *stream)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return 0;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data || !raidkon_unified_stream_handler(data)) {
		return 0;
	}

	if (data->kind != RAIDKON_UNIFIED_KIND_IO && data->kind != RAIDKON_UNIFIED_KIND_SOCKET) {
		return 0;
	}

	return raidkon_unified_instanceof(raidkon_unified_stream_handler(data), RAIDKON_STREAM_INTERFACE);
}

bool raidkon_unified_stream_is_native_backed_proc_pipe(php_stream *stream)
{
	raidkon_unified_stream_data *data;
	zend_object *handler;

	if (!stream) {
		return 0;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data || !raidkon_unified_stream_handler(data)) {
		return 0;
	}

	handler = raidkon_unified_resource_stream_resolve_handler(raidkon_unified_stream_handler(data));
	if (!handler) {
		return 0;
	}

	return raidkon_unified_resource_stream_native_select_fd(handler) >= 0;
}

zend_object *raidkon_unified_stream_handler_object(php_stream *stream)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return NULL;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data) {
		return NULL;
	}

	return raidkon_unified_stream_handler(data);
}

void raidkon_unified_stream_sync_poll_pipe(php_stream *stream, bool watch_write)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data) {
		return;
	}

	if (raidkon_unified_stream_handler(data)
		&& raidkon_unified_resource_stream_native_select_fd(raidkon_unified_stream_handler(data)) >= 0) {
		return;
	}

	raidkon_unified_poll_pipe_sync(data, watch_write);
}

static bool raidkon_unified_native_fd_select_ready(int fd, bool watch_read, bool watch_write, bool watch_except)
{
	struct pollfd pfd;
	short events;
	short ready_mask;

	if (fd < 0) {
		return 0;
	}

	if (watch_write) {
		events = POLLOUT;
		ready_mask = POLLOUT;
	} else if (watch_except) {
		events = POLLPRI;
		ready_mask = POLLPRI | POLLIN;
	} else {
		events = POLLIN | POLLPRI;
		ready_mask = POLLIN | POLLPRI;
	}

	pfd.fd = fd;
	pfd.events = events;
	pfd.revents = 0;
	if (poll(&pfd, 1, 0) <= 0) {
		return 0;
	}

	return (pfd.revents & ready_mask) != 0;
}

bool raidkon_unified_stream_check_select_ready(
	php_stream *stream,
	bool watch_read,
	bool watch_write,
	bool watch_except
)
{
	raidkon_unified_stream_data *data;
	int native_fd;

	if (!stream) {
		return 0;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data || !raidkon_unified_stream_handler(data)) {
		return 0;
	}

	if (data->native_backed) {
		native_fd = raidkon_unified_resource_stream_native_select_fd(raidkon_unified_stream_handler(data));
		return raidkon_unified_native_fd_select_ready(native_fd, watch_read, watch_write, watch_except);
	}

	if (raidkon_unified_stream_select_depth_active()) {
		native_fd = raidkon_unified_stream_select_poll_fd(stream, watch_write);
		return raidkon_unified_native_fd_select_ready(native_fd, watch_read, watch_write, watch_except);
	}

	if (watch_write && raidkon_unified_handler_bool(data, "isWritableForSelect")) {
		return 1;
	}
	if (watch_read && raidkon_unified_handler_bool(data, "isReadableForSelect")) {
		return 1;
	}
	if (watch_except && raidkon_unified_handler_bool(data, "isExceptForSelect")) {
		return 1;
	}

	return 0;
}

int raidkon_unified_stream_select_poll_fd(php_stream *stream, bool watch_write)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return -1;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data) {
		return -1;
	}

	if (raidkon_unified_stream_handler(data)) {
		int native_fd = raidkon_unified_resource_stream_native_select_fd(raidkon_unified_stream_handler(data));

		if (native_fd >= 0) {
			return native_fd;
		}
	}

	raidkon_unified_poll_pipe_sync(data, watch_write);
	if (!raidkon_unified_poll_pipe_ensure(data)) {
		return -1;
	}

	return watch_write ? data->poll_w : data->poll_r;
}

int raidkon_unified_stream_select_poll_fd_nosync(php_stream *stream, bool watch_write)
{
	raidkon_unified_stream_data *data;

	if (!stream) {
		return -1;
	}

	data = raidkon_unified_stream_data_from(stream);
	if (!data) {
		return -1;
	}

	if (raidkon_unified_stream_handler(data)) {
		int native_fd = raidkon_unified_resource_stream_native_select_fd(raidkon_unified_stream_handler(data));

		if (native_fd >= 0) {
			return native_fd;
		}
	}

	if (!raidkon_unified_poll_pipe_ensure(data)) {
		return -1;
	}

	return watch_write ? data->poll_w : data->poll_r;
}

php_stream *raidkon_unified_stream_create(zend_object *handler)
{
	raidkon_unified_stream_data *data;
	php_stream *stream;

	handler = raidkon_unified_stream_unwrap_proxy_handler(handler);

	data = ecalloc(1, sizeof(*data));
	ZVAL_UNDEF(&data->handler);
	data->kind = raidkon_unified_detect_kind(handler);
	data->native_backed = raidkon_unified_resource_stream_native_select_fd(handler) >= 0;
	data->poll_r = RAIDKON_UNIFIED_POLL_INVALID;
	data->poll_w = RAIDKON_UNIFIED_POLL_INVALID;
	ZVAL_OBJ_COPY(&data->handler, handler);

	switch (data->kind) {
		case RAIDKON_UNIFIED_KIND_DIRECTORY:
			stream = raidkon_unified_stream_create_directory(data);
			break;
		case RAIDKON_UNIFIED_KIND_SOCKET:
		case RAIDKON_UNIFIED_KIND_IO:
			stream = raidkon_unified_stream_create_io(data);
			break;
		default:
			stream = NULL;
			break;
	}

	if (!stream) {
		raidkon_unified_stream_data_free(data);
		return NULL;
	}

	return stream;
}
