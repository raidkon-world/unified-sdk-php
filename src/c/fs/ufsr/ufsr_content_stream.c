#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../stream/stream_interfaces.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_smart_str.h"
#include <string.h>
#include <unistd.h>

zend_class_entry *raidkon_ufsr_content_stream_ce;

static zend_object_handlers raidkon_ufsr_content_stream_handlers;

static inline raidkon_ufsr_content_stream_object *raidkon_ufsr_content_stream_from_obj(zend_object *obj)
{
	return (raidkon_ufsr_content_stream_object *) ((char *) obj - XtOffsetOf(raidkon_ufsr_content_stream_object, std));
}

static void raidkon_ufsr_content_stream_free_obj(zend_object *obj)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(obj);

	if (s->mode) {
		zend_string_release(s->mode);
	}
	if (s->uri) {
		zend_string_release(s->uri);
	}
	if (s->write_buffer) {
		zend_string_release(s->write_buffer);
	}
	if (s->backing_cache) {
		zend_string_release(s->backing_cache);
	}
	if (s->owner_path) {
		zend_string_release(s->owner_path);
	}
	if (Z_TYPE(s->owner_fs) != IS_UNDEF) {
		zval_ptr_dtor(&s->owner_fs);
	}
	zval_ptr_dtor(&s->read_range);
	zval_ptr_dtor(&s->persist);
	zval_ptr_dtor(&s->persist_append);
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_ufsr_content_stream_create_obj(zend_class_entry *ce)
{
	raidkon_ufsr_content_stream_object *s;

	s = ecalloc(1, sizeof(*s));
	zend_object_std_init(&s->std, ce);
	object_properties_init(&s->std, ce);
	ZVAL_UNDEF(&s->read_range);
	ZVAL_UNDEF(&s->persist);
	ZVAL_UNDEF(&s->persist_append);
	ZVAL_UNDEF(&s->owner_fs);
	s->native_io = 0;
	s->std.handlers = &raidkon_ufsr_content_stream_handlers;

	return &s->std;
}

static bool raidkon_ufsr_mode_is_readonly(zend_string *mode)
{
	return !strstr(ZSTR_VAL(mode), "+")
		&& !strstr(ZSTR_VAL(mode), "w")
		&& !strstr(ZSTR_VAL(mode), "a")
		&& !strstr(ZSTR_VAL(mode), "x");
}

static bool raidkon_ufsr_mode_truncates(zend_string *mode)
{
	return strstr(ZSTR_VAL(mode), "w") != NULL && strstr(ZSTR_VAL(mode), "a") == NULL;
}

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_cs_readOnly, 0, 4, raidkon\\unified\\fs\\provider\\ufsr\\ContentStream, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
	ZEND_ARG_CALLABLE_INFO(0, readRange, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, uri, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_cs_readWrite, 0, 5, raidkon\\unified\\fs\\provider\\ufsr\\ContentStream, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
	ZEND_ARG_CALLABLE_INFO(0, readRange, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, uri, IS_STRING, 0)
	ZEND_ARG_CALLABLE_INFO(0, persist, 0)
	ZEND_ARG_CALLABLE_INFO(0, persistAppend, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_cs_of, 0, 3, raidkon\\unified\\fs\\provider\\ufsr\\ContentStream, 0)
	ZEND_ARG_TYPE_INFO(0, initial, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, uri, IS_STRING, 0)
	ZEND_ARG_CALLABLE_INFO(0, persist, 1)
ZEND_END_ARG_INFO()

/* raidkon_ufsr_cs_new_object заводит объект потока и раскладывает общие поля.
 *
 * Фабрики ниже — не удобство ради удобства: EmbedFs::open() вызывает именно
 * ContentStream::readOnly/readWrite/of. Пока их не было в C-классе, любой
 * перехваченный fopen приходил в «Call to undefined method», и запись в дерево
 * проекта была невозможна. */
static raidkon_ufsr_content_stream_object *raidkon_ufsr_cs_new_object(
	zval *return_value,
	zend_long size,
	zend_string *mode,
	zend_string *uri
)
{
	zend_object *obj;

	object_init_ex(return_value, raidkon_ufsr_content_stream_ce);
	obj = Z_OBJ_P(return_value);

	{
		raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(obj);

		s->size = (int) size;
		s->mode = zend_string_copy(mode);
		s->uri = zend_string_copy(uri);
		s->closed = 0;
		s->native_io = 0;
		s->append_mode = strchr(ZSTR_VAL(mode), 'a') != NULL;
		s->chunk_size = 8192;

		return s;
	}
}

PHP_METHOD(raidkon_ufsr_content_stream, readOnly)
{
	zend_long size;
	zval *read_range;
	zend_string *mode, *uri;
	raidkon_ufsr_content_stream_object *s;

	ZEND_PARSE_PARAMETERS_START(4, 4)
		Z_PARAM_LONG(size)
		Z_PARAM_ZVAL(read_range)
		Z_PARAM_STR(mode)
		Z_PARAM_STR(uri)
	ZEND_PARSE_PARAMETERS_END();

	s = raidkon_ufsr_cs_new_object(return_value, size, mode, uri);
	ZVAL_COPY(&s->read_range, read_range);
}

PHP_METHOD(raidkon_ufsr_content_stream, readWrite)
{
	zend_long size;
	zval *read_range, *persist, *persist_append = NULL;
	zend_string *mode, *uri;
	raidkon_ufsr_content_stream_object *s;

	ZEND_PARSE_PARAMETERS_START(5, 6)
		Z_PARAM_LONG(size)
		Z_PARAM_ZVAL(read_range)
		Z_PARAM_STR(mode)
		Z_PARAM_STR(uri)
		Z_PARAM_ZVAL(persist)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(persist_append)
	ZEND_PARSE_PARAMETERS_END();

	s = raidkon_ufsr_cs_new_object(return_value, size, mode, uri);
	ZVAL_COPY(&s->read_range, read_range);
	ZVAL_COPY(&s->persist, persist);
	if (persist_append) {
		ZVAL_COPY(&s->persist_append, persist_append);
	}

	/* Содержимое НЕ поднимаем здесь: readRange — это PHP-замыкание, которое
	 * само ходит через host-мост, а вложенный вызов из конструктора рвёт
	 * кучу (проверено: zend_mm_heap corrupted на первом же append).
	 * Для 'a' дописывание делает persistAppend на Go-стороне, ему текущее
	 * содержимое знать не нужно. */
	if (strchr(ZSTR_VAL(mode), 'a') != NULL) {
		s->position = s->size;
	}
}

PHP_METHOD(raidkon_ufsr_content_stream, of)
{
	zend_string *initial, *mode, *uri;
	zval *persist = NULL;
	raidkon_ufsr_content_stream_object *s;

	ZEND_PARSE_PARAMETERS_START(3, 4)
		Z_PARAM_STR(initial)
		Z_PARAM_STR(mode)
		Z_PARAM_STR(uri)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL(persist)
	ZEND_PARSE_PARAMETERS_END();

	s = raidkon_ufsr_cs_new_object(return_value, (zend_long) ZSTR_LEN(initial), mode, uri);
	s->write_buffer = zend_string_copy(initial);
	s->size = (int) ZSTR_LEN(initial);
	if (persist) {
		ZVAL_COPY(&s->persist, persist);
	}
	/* 'a' открывается на конце файла, остальные режимы — с начала. */
	s->position = strchr(ZSTR_VAL(mode), 'a') != NULL ? (int) ZSTR_LEN(initial) : 0;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_isReadOnlyMode, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, isReadOnlyMode)
{
	zend_string *mode;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mode)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_ufsr_mode_is_readonly(mode));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_modeTruncatesOnOpen, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, modeTruncatesOnOpen)
{
	zend_string *mode;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(mode)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(raidkon_ufsr_mode_truncates(mode));
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_read, 0, 1, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, length, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, read)
{
	zend_long length;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));
	zval args[2], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(length)
	ZEND_PARSE_PARAMETERS_END();

	if (s->closed || s->position >= s->size) {
		RETURN_EMPTY_STRING();
	}
	if (length <= 0) {
		length = s->size - s->position;
	}
	if (s->backing_cache) {
		size_t take = (size_t) length;
		if (s->position + (int) take > s->size) {
			take = s->size - s->position;
		}
		RETURN_STRINGL(ZSTR_VAL(s->backing_cache) + s->position, take);
	}
	if (Z_TYPE(s->read_range) == IS_UNDEF) {
		RETURN_EMPTY_STRING();
	}
	ZVAL_LONG(&args[0], s->position);
	ZVAL_LONG(&args[1], length);
	ZVAL_UNDEF(&ret);
	/* Closure передаётся в слот function_name (object и scope — NULL).
	 * Раньше замыкание уходило в слот object, PHP разыменовывал не тот
	 * указатель, и это давало SIGSEGV addr=0x8. */
	call_user_function(NULL, NULL, &s->read_range, &ret, 2, args);
	if (Z_TYPE(ret) == IS_STRING) {
		s->position += (int) ZSTR_LEN(Z_STR(ret));
		RETURN_STR(Z_STR(ret));
	}
	zval_ptr_dtor(&ret);
	RETURN_EMPTY_STRING();
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_write, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, data, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, write)
{
	zend_string *data;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));


	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(data)
	ZEND_PARSE_PARAMETERS_END();

	if (s->closed) {
		RETURN_LONG(0);
	}

	if (Z_TYPE(s->persist) == IS_UNDEF) {
		RETURN_LONG(0);
	}
	if (!s->write_buffer) {
		/* ZSTR_EMPTY_ALLOC() — интернированная строка: её нельзя освобождать
		 * ниже через zend_string_release, иначе куча ломается. Именно это
		 * роняло fopen('ab')/fopen('cb'): у них буфер пуст при открытии,
		 * а write() затем отпускал интернированную пустую строку. */
		s->write_buffer = zend_string_init("", 0, 0);
	}

	/* 'a' дописывает, а не перезаписывает. У открытого на дозапись файла
	 * буфер пуст, поэтому общий путь ниже записал бы только новые байты и
	 * потерял прежнее содержимое: RotatingFileHandlerTest::testReuseCurrentFile
	 * ждёт 'foo' + 'test', а получал 'test'. persist_append шлёт
	 * fs.putContent с append=true, и UFSR приклеивает байты к файлу. */
	if (s->append_mode && Z_TYPE(s->persist_append) != IS_UNDEF) {
		zval arg, ret;

		{
			char dbg[200];
			int dl = snprintf(dbg, sizeof(dbg), "A1 append path bytes=%zu pos=%d size=%d\n",
				ZSTR_LEN(data), s->position, s->size);
			if (dl > 0) {
				(void) write(2, dbg, (size_t) dl);
			}
		}
		ZVAL_STR_COPY(&arg, data);
		ZVAL_UNDEF(&ret);
		if (call_user_function(NULL, NULL, &s->persist_append, &ret, 1, &arg) != SUCCESS
			|| Z_TYPE(ret) == IS_FALSE
		) {
			{
				const char m[] = "A2 append FAILED\n";
				(void) write(2, m, sizeof(m) - 1);
			}
			zval_ptr_dtor(&arg);
			if (Z_TYPE(ret) != IS_UNDEF) {
				zval_ptr_dtor(&ret);
			}
			RETURN_LONG(0);
		}
		{
			const char m[] = "A3 append OK\n";
			(void) write(2, m, sizeof(m) - 1);
		}
		zval_ptr_dtor(&arg);
		zval_ptr_dtor(&ret);

		s->position += (int) ZSTR_LEN(data);
		s->size = s->position;

		RETURN_LONG((zend_long) ZSTR_LEN(data));
	}
	{
		smart_str buf = {0};
		size_t head_len = (size_t) s->position;
		size_t tail_start = (size_t) s->position + ZSTR_LEN(data);

		if (head_len > ZSTR_LEN(s->write_buffer)) {
			head_len = ZSTR_LEN(s->write_buffer);
		}
		smart_str_appendl(&buf, ZSTR_VAL(s->write_buffer), head_len);
		smart_str_appendl(&buf, ZSTR_VAL(data), ZSTR_LEN(data));
		if (tail_start < ZSTR_LEN(s->write_buffer)) {
			smart_str_appendl(&buf, ZSTR_VAL(s->write_buffer) + tail_start, ZSTR_LEN(s->write_buffer) - tail_start);
		}
		smart_str_0(&buf);
		if (s->write_buffer) {
			zend_string_release(s->write_buffer);
		}
		s->write_buffer = buf.s ? buf.s : zend_string_init("", 0, 0);
		s->size = (int) ZSTR_LEN(s->write_buffer);
		s->position += (int) ZSTR_LEN(data);
	}
	{
		zval arg, ret;

		ZVAL_STR_COPY(&arg, s->write_buffer);
		ZVAL_UNDEF(&ret);
		if (call_user_function(CG(function_table), &s->persist, NULL, &ret, 1, &arg) != SUCCESS
			|| Z_TYPE(ret) == IS_FALSE
		) {
			zval_ptr_dtor(&arg);
			if (Z_TYPE(ret) != IS_UNDEF) {
				zval_ptr_dtor(&ret);
			}
			RETURN_LONG(0);
		}
		zval_ptr_dtor(&arg);
		zval_ptr_dtor(&ret);
	}
	RETURN_LONG((zend_long) ZSTR_LEN(data));
}

PHP_METHOD(raidkon_ufsr_content_stream, eof)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(s->closed || s->position >= s->size);
}

PHP_METHOD(raidkon_ufsr_content_stream, tell)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(s->position);
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_seek, 0, 2, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, whence, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, seek)
{
	zend_long offset, whence;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_LONG(whence)
	ZEND_PARSE_PARAMETERS_END();

	switch (whence) {
		case SEEK_CUR:
			s->position += (int) offset;
			break;
		case SEEK_END:
			s->position = s->size + (int) offset;
			break;
		default:
			s->position = (int) offset;
			break;
	}
	if (s->position < 0) {
		s->position = 0;
	}
	RETURN_LONG(s->position);
}

PHP_METHOD(raidkon_ufsr_content_stream, close)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	s->closed = 1;
}

PHP_METHOD(raidkon_ufsr_content_stream, getMode)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	if (!s->mode) {
		RETURN_EMPTY_STRING();
	}
	RETURN_STR_COPY(s->mode);
}

PHP_METHOD(raidkon_ufsr_content_stream, getUri)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	if (!s->uri) {
		RETURN_NULL();
	}
	RETURN_STR_COPY(s->uri);
}

PHP_METHOD(raidkon_ufsr_content_stream, isReadable)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	if (!s->mode) {
		RETURN_FALSE;
	}
	RETURN_BOOL(strchr(ZSTR_VAL(s->mode), 'r') != NULL || strchr(ZSTR_VAL(s->mode), '+') != NULL);
}

PHP_METHOD(raidkon_ufsr_content_stream, isWritable)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(Z_TYPE(s->persist) != IS_UNDEF || Z_TYPE(s->persist_append) != IS_UNDEF);
}

PHP_METHOD(raidkon_ufsr_content_stream, isSeekable)
{
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_content_stream, flush)
{
}

static const zend_function_entry raidkon_ufsr_content_stream_methods[] = {
	ZEND_ME(raidkon_ufsr_content_stream, readOnly, arginfo_raidkon_ufsr_cs_readOnly, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, readWrite, arginfo_raidkon_ufsr_cs_readWrite, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, of, arginfo_raidkon_ufsr_cs_of, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, isReadOnlyMode, arginfo_raidkon_ufsr_cs_isReadOnlyMode, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, modeTruncatesOnOpen, arginfo_raidkon_ufsr_cs_modeTruncatesOnOpen, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, read, arginfo_raidkon_ufsr_cs_read, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, write, arginfo_raidkon_ufsr_cs_write, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, eof, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, tell, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, seek, arginfo_raidkon_ufsr_cs_seek, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, close, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getMode, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getUri, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isReadable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isWritable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isSeekable, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, flush, arginfo_raidkon_no_params, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_ufsr_register_content_stream_class(void)
{
	zend_class_entry ce;

	raidkon_ufsr_content_stream_handlers = *zend_get_std_object_handlers();
	raidkon_ufsr_content_stream_handlers.offset = XtOffsetOf(raidkon_ufsr_content_stream_object, std);
	raidkon_ufsr_content_stream_handlers.free_obj = raidkon_ufsr_content_stream_free_obj;

	INIT_CLASS_ENTRY(ce, RAIDKON_UFSR_NS "ContentStream", raidkon_ufsr_content_stream_methods);
	raidkon_ufsr_content_stream_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_ufsr_content_stream_ce->create_object = raidkon_ufsr_content_stream_create_obj;
	if (raidkon_unified_stream_interface_ce) {
		zend_class_implements(raidkon_ufsr_content_stream_ce, 1, raidkon_unified_stream_interface_ce);
	}
}