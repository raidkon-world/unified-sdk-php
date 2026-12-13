#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "main/php_streams.h"
#include "main/php_network.h"
#include "ext/standard/php_filestat.h"
#include "Zend/zend_exceptions.h"
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

zend_class_entry *raidkon_ufsr_image_ce;

static zend_object_handlers raidkon_ufsr_image_handlers;

static inline raidkon_ufsr_image_object *raidkon_ufsr_image_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_image_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_image_object, std));
}

raidkon_ufsr_image_object *raidkon_ufsr_image_from_zval(zval *zv)
{
	if (!zv || Z_TYPE_P(zv) != IS_OBJECT || !instanceof_function(Z_OBJCE_P(zv), raidkon_ufsr_image_ce)) {
		return NULL;
	}

	return raidkon_ufsr_image_from_obj(Z_OBJ_P(zv));
}

static void raidkon_ufsr_image_free_obj(zend_object *obj)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(obj);

	raidkon_ufsr_image_close(img);
	if (img->path) {
		zend_string_release(img->path);
		img->path = NULL;
	}
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_ufsr_image_create_obj(zend_class_entry *ce)
{
	raidkon_ufsr_image_object *img;

	img = ecalloc(1, sizeof(*img));
	zend_object_std_init(&img->std, ce);
	object_properties_init(&img->std, ce);
	img->fd = -1;
	img->path = NULL;
	img->writable = 0;
	img->std.handlers = &raidkon_ufsr_image_handlers;

	return &img->std;
}

php_stream *raidkon_ufsr_open_host_file(const char *path, const char *mode)
{
	int flags = O_RDONLY;
	int fd;
	const char *stream_mode = "rb";

	if (!path || !mode) {
		return NULL;
	}
	/* Образ UFSR и его sidecar — файлы хоста, не объекты виртуального mount.
	 * php_stream_open_wrapper попадает в file-hook и разбирает этот путь как mount. */
	if (strchr(mode, '+') || strchr(mode, 'w') || strchr(mode, 'a') || strchr(mode, 'c')) {
		flags = O_RDWR | O_CREAT;
		stream_mode = "r+b";
	}
	fd = open(path, flags, 0666);
	if (fd < 0) {
		return NULL;
	}

	return php_stream_fopen_from_fd(fd, stream_mode, NULL);
}

void raidkon_ufsr_image_close(raidkon_ufsr_image_object *img)
{
	if (!img) {
		return;
	}
	if (img->fd >= 0) {
		if (img->writable) {
			fsync(img->fd);
		}
		close(img->fd);
		img->fd = -1;
	}
}

static int raidkon_ufsr_open_host_fd(const char *path, int writable)
{
	int flags = writable ? (O_RDWR | O_CREAT) : O_RDONLY;

	if (!path) {
		return -1;
	}

	return open(path, flags, 0666);
}

bool raidkon_ufsr_image_ensure_open(raidkon_ufsr_image_object *img)
{
	if (!img) {
		return 0;
	}
	if (img->fd >= 0) {
		return 1;
	}
	if (!img->path) {
		return 0;
	}
	img->fd = raidkon_ufsr_open_host_fd(ZSTR_VAL(img->path), img->writable);

	return img->fd >= 0;
}

static bool raidkon_ufsr_image_write_fd(
	raidkon_ufsr_image_object *img, int64_t offset, const char *bytes, size_t len
)
{
	size_t pos = 0;

	if (!img || img->fd < 0) {
		return 0;
	}
	while (pos < len) {
		ssize_t n = pwrite(img->fd, bytes + pos, len - pos, (off_t) offset + (off_t) pos);

		if (n <= 0) {
			return 0;
		}
		pos += (size_t) n;
	}

	return 1;
}

static size_t raidkon_ufsr_image_read_fd(
	raidkon_ufsr_image_object *img, int64_t offset, char *buf, size_t len
)
{
	size_t pos = 0;

	if (!img || img->fd < 0) {
		return 0;
	}
	while (pos < len) {
		ssize_t n = pread(img->fd, buf + pos, len - pos, (off_t) offset + (off_t) pos);

		if (n <= 0) {
			break;
		}
		pos += (size_t) n;
	}

	return pos;
}

zend_string *raidkon_ufsr_image_read(raidkon_ufsr_image_object *img, int64_t offset, int64_t length)
{
	char buf[8192];
	size_t to_read;
	size_t got;

	if (!img || img->fd < 0 || length <= 0) {
		return ZSTR_EMPTY_ALLOC();
	}
	if (length > (int64_t) sizeof(buf)) {
		zend_string *out = zend_string_alloc((size_t) length, 0);

		got = raidkon_ufsr_image_read_fd(img, offset, ZSTR_VAL(out), (size_t) length);
		if (got == 0) {
			zend_string_release(out);

			return ZSTR_EMPTY_ALLOC();
		}
		ZSTR_VAL(out)[got] = '\0';
		ZSTR_LEN(out) = got;

		return out;
	}
	to_read = (size_t) length;
	got = raidkon_ufsr_image_read_fd(img, offset, buf, to_read);
	if (got == 0) {
		return ZSTR_EMPTY_ALLOC();
	}

	return zend_string_init(buf, got, 0);
}

bool raidkon_ufsr_image_write(raidkon_ufsr_image_object *img, int64_t offset, const char *bytes, size_t len)
{
	if (!img || img->fd < 0 || !img->writable) {
		raidkon_ufsr_throw_runtime("image is read-only");

		return 0;
	}
	if (!raidkon_ufsr_image_write_fd(img, offset, bytes, len)) {
		raidkon_ufsr_throw_runtime("short write to UFSR image");

		return 0;
	}

	return 1;
}

bool raidkon_ufsr_image_write_persistent(raidkon_ufsr_image_object *img, int64_t offset, const char *bytes, size_t len)
{
	return raidkon_ufsr_image_write(img, offset, bytes, len);
}

int64_t raidkon_ufsr_image_size(raidkon_ufsr_image_object *img)
{
	struct stat st;

	if (!img || img->fd < 0) {
		return 0;
	}
	if (fstat(img->fd, &st) != 0) {
		return 0;
	}

	return (int64_t) st.st_size;
}

int64_t raidkon_ufsr_image_refresh_size(raidkon_ufsr_image_object *img)
{
	if (!img || !img->path) {
		return raidkon_ufsr_image_size(img);
	}
	php_clear_stat_cache(1, ZSTR_VAL(img->path), ZSTR_LEN(img->path));

	return raidkon_ufsr_image_size(img);
}

bool raidkon_ufsr_image_truncate(raidkon_ufsr_image_object *img, int64_t size)
{
	if (!img || img->fd < 0 || !img->writable) {
		raidkon_ufsr_throw_runtime("image is read-only");

		return 0;
	}
	if (ftruncate(img->fd, (off_t) size) != 0) {
		raidkon_ufsr_throw_runtime("cannot truncate UFSR image");

		return 0;
	}

	return 1;
}

void raidkon_ufsr_image_sync(raidkon_ufsr_image_object *img)
{
	if (!img || img->fd < 0) {
		return;
	}
	fsync(img->fd);
}

bool raidkon_ufsr_image_flock(raidkon_ufsr_image_object *img, int operation)
{
	if (!img || img->fd < 0) {
		return 0;
	}

	return flock(img->fd, operation) == 0;
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_ufsr_image_construct, 0, 0, 2)
	ZEND_ARG_TYPE_INFO(0, path, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, writable, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_path, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_read, 0, 2, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, length, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_write, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, bytes, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_size, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_refreshSize, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_truncate, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_sync, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_flock, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, operation, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_image_close, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_image, __construct)
{
	zend_string *path;
	bool writable;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(path)
		Z_PARAM_BOOL(writable)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));
	img->writable = writable;
	img->fd = raidkon_ufsr_open_host_fd(ZSTR_VAL(path), writable);
	if (img->fd < 0) {
		zend_throw_exception(zend_ce_exception, "cannot open UFSR image", 0);

		RETURN_THROWS();
	}
	img->path = zend_string_copy(path);
	img->writable = writable;
}

PHP_METHOD(raidkon_ufsr_image, path)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));

	if (!img->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(img->path);
}

PHP_METHOD(raidkon_ufsr_image, basePath)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));

	if (!img->path) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(img->path);
}

PHP_METHOD(raidkon_ufsr_image, read)
{
	zend_long offset, length;
	raidkon_ufsr_image_object *img;
	zend_string *data;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));
	data = raidkon_ufsr_image_read(img, (int) offset, (int) length);
	RETURN_STR(data);
}

PHP_METHOD(raidkon_ufsr_image, write)
{
	zend_long offset;
	zend_string *bytes;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_STR(bytes)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));
	if (!raidkon_ufsr_image_write(img, (int) offset, ZSTR_VAL(bytes), ZSTR_LEN(bytes))) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_image, size)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(raidkon_ufsr_image_size(img));
}

PHP_METHOD(raidkon_ufsr_image, refreshSize)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(raidkon_ufsr_image_refresh_size(img));
}

PHP_METHOD(raidkon_ufsr_image, truncate)
{
	zend_long size;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));
	if (!raidkon_ufsr_image_truncate(img, (int) size)) {
		RETURN_THROWS();
	}
}

PHP_METHOD(raidkon_ufsr_image, sync)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));

	raidkon_ufsr_image_sync(img);
}

PHP_METHOD(raidkon_ufsr_image, flock)
{
	zend_long operation;
	raidkon_ufsr_image_object *img;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(operation)
	ZEND_PARSE_PARAMETERS_END();

	img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));
	RETURN_BOOL(raidkon_ufsr_image_flock(img, (int) operation));
}

PHP_METHOD(raidkon_ufsr_image, close)
{
	raidkon_ufsr_image_object *img = raidkon_ufsr_image_from_obj(Z_OBJ_P(getThis()));

	raidkon_ufsr_image_close(img);
}

static const zend_function_entry raidkon_ufsr_image_methods[] = {
	ZEND_ME(raidkon_ufsr_image, __construct, arginfo_raidkon_ufsr_image_construct, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, path, arginfo_raidkon_ufsr_image_path, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, basePath, arginfo_raidkon_ufsr_image_path, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, read, arginfo_raidkon_ufsr_image_read, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, write, arginfo_raidkon_ufsr_image_write, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, size, arginfo_raidkon_ufsr_image_size, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, refreshSize, arginfo_raidkon_ufsr_image_refreshSize, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, truncate, arginfo_raidkon_ufsr_image_truncate, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, sync, arginfo_raidkon_ufsr_image_sync, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, flock, arginfo_raidkon_ufsr_image_flock, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_image, close, arginfo_raidkon_ufsr_image_close, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_image_class(void)
{
	zend_class_entry ce;

	raidkon_ufsr_image_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_image_handlers.offset = XtOffsetOf(raidkon_ufsr_image_object, std);
	raidkon_ufsr_image_handlers.free_obj = raidkon_ufsr_image_free_obj;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "Image", raidkon_ufsr_image_methods);
	raidkon_ufsr_image_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_image_ce->create_object = raidkon_ufsr_image_create_obj;
}
