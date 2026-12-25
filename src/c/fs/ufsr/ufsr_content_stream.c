#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "ufsr_internal.h"
#include "../../stream/stream_interfaces.h"
#include "../../stream/stream_enums.h"
#include "../../spl/fs/fs.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_enum.h"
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

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_cs_backing, 0, 4, raidkon\\unified\\fs\\provider\\ufsr\\ContentStream, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
	ZEND_ARG_CALLABLE_INFO(0, readRange, 0)
	ZEND_ARG_TYPE_INFO(0, mode, IS_STRING, 0)
	ZEND_ARG_TYPE_INFO(0, uri, IS_STRING, 0)
	ZEND_ARG_CALLABLE_INFO(0, persist, 1)
	ZEND_ARG_CALLABLE_INFO(0, persistAppend, 1)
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

// ContentStream::backing — поток поверх внешнего источника через readRange.
//
// Отличие от readWrite: persist и persistAppend опциональны (могут быть null),
// а содержимое подтягивается лениво при первом seek — тест ждёт, что readRange
// не вызывается ни при создании, ни при append-записи, и ровно один раз
// после seek(0). read() уже умеет работать через backing_cache.
PHP_METHOD(raidkon_ufsr_content_stream, backing)
{
	zend_long size;
	zval *read_range, *persist = NULL, *persist_append = NULL;
	zend_string *mode, *uri;
	raidkon_ufsr_content_stream_object *s;

	ZEND_PARSE_PARAMETERS_START(4, 6)
		Z_PARAM_LONG(size)
		Z_PARAM_ZVAL(read_range)
		Z_PARAM_STR(mode)
		Z_PARAM_STR(uri)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL_OR_NULL(persist)
		Z_PARAM_ZVAL_OR_NULL(persist_append)
	ZEND_PARSE_PARAMETERS_END();

	s = raidkon_ufsr_cs_new_object(return_value, size, mode, uri);
	ZVAL_COPY(&s->read_range, read_range);
	if (persist && Z_TYPE_P(persist) != IS_NULL) {
		ZVAL_COPY(&s->persist, persist);
	}
	if (persist_append && Z_TYPE_P(persist_append) != IS_NULL) {
		ZVAL_COPY(&s->persist_append, persist_append);
	}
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
		// Границу берём по длине кэша, а не по s->size: источник мог вернуть
		// меньше, чем заявлено в size, и чтение по size захватывало байт за
		// концом строки.
		size_t avail = ZSTR_LEN(s->backing_cache) - (size_t) s->position;
		size_t take = (size_t) length < avail ? (size_t) length : avail;

		RETURN_STRINGL(ZSTR_VAL(s->backing_cache) + s->position, take);
	}
	// Поток, созданный UfsrFs::open, не имеет ни backing_cache, ни read_range:
	// содержимое уже лежит в write_buffer. Без этой ветки read() возвращал
	// пустую строку, и 'a+' после seek(0) не видел записанного.
	if (s->write_buffer && Z_TYPE(s->read_range) == IS_UNDEF) {
		size_t avail = ZSTR_LEN(s->write_buffer) - (size_t) s->position;
		size_t take = (size_t) length < avail ? (size_t) length : avail;
		const char *from = ZSTR_VAL(s->write_buffer) + s->position;

		s->position += (int) take;
		RETURN_STRINGL(from, take);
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

	// Замыкания persist может не быть в двух случаях:
	//  - поток из UfsrFs::open: писать надо через owner_fs;
	//  - поток из ContentStream::of без persist: он живёт только в памяти,
	//    и запись идёт в write_buffer (persist вызывать не нужно).
	// Раньше во втором случае write() возвращал 0, и 'r+'/'w+' на
	// in-memory потоке не записывали ничего.
	bool in_memory = Z_TYPE(s->persist) == IS_UNDEF && Z_TYPE(s->owner_fs) != IS_OBJECT;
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
	if (s->append_mode && (Z_TYPE(s->persist_append) != IS_UNDEF || Z_TYPE(s->owner_fs) == IS_OBJECT)) {
		zval arg, ret;

		ZVAL_STR_COPY(&arg, data);
		ZVAL_UNDEF(&ret);
		bool appended;

		if (Z_TYPE(s->persist_append) != IS_UNDEF) {
			appended = call_user_function(NULL, NULL, &s->persist_append, &ret, 1, &arg) == SUCCESS
				&& Z_TYPE(ret) != IS_FALSE;
		} else {
			// Фолбэк: собрать текущее содержимое + новые байты и записать
			// через fs.putContent. Метода appendContent у C-реализации нет,
			// а putContent без режима перезаписал бы файл.
			zval path_arg, merged_arg, put_ret;
			zend_string *current = s->write_buffer
				? zend_string_copy(s->write_buffer)
				: ZSTR_EMPTY_ALLOC();
			smart_str merged = {0};

			smart_str_appendl(&merged, ZSTR_VAL(current), ZSTR_LEN(current));
			smart_str_appendl(&merged, ZSTR_VAL(data), ZSTR_LEN(data));
			smart_str_0(&merged);
			zend_string_release(current);

			ZVAL_STR_COPY(&path_arg, s->owner_path);
			ZVAL_STR_COPY(&merged_arg, merged.s ? merged.s : ZSTR_EMPTY_ALLOC());
			ZVAL_UNDEF(&put_ret);
			appended = zend_call_method(
				Z_OBJ(s->owner_fs), NULL, NULL,
				"putContent", sizeof("putContent") - 1,
				&put_ret, 2, &path_arg, &merged_arg
			) != NULL && Z_TYPE(put_ret) != IS_FALSE && Z_TYPE(put_ret) != IS_NULL;
			zval_ptr_dtor(&path_arg);
			zval_ptr_dtor(&merged_arg);
			if (Z_TYPE(put_ret) != IS_UNDEF) {
				zval_ptr_dtor(&put_ret);
			}
			if (s->write_buffer) {
				zend_string_release(s->write_buffer);
			}
			s->write_buffer = merged.s ? merged.s : zend_string_init("", 0, 0);
		}
		if (!appended) {
			zval_ptr_dtor(&arg);
			if (Z_TYPE(ret) != IS_UNDEF) {
				zval_ptr_dtor(&ret);
			}
			RETURN_LONG(0);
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
		/* call_user_function(function_table, object, function_name, retval, argc, args).
		 * Здесь стояло (CG(function_table), &s->persist, NULL, ...): второй
		 * аргумент — это zend_object*, а передавался zval с callable, третий —
		 * имя функции, а передавался NULL. Вызов уходил в разрешение функции
		 * по NULL-имени и падал SIGSEGV (addr=0x8) на первом же fwrite в
		 * файл внутри бандла.
		 *
		 * Верная форма — как в ветке append выше и как в rest проекта:
		 * замыкание передаётся третьим аргументом, объекта нет.
		 *
		 * Именно поэтому падал любой fwrite: guzzle-psr7, flysystem и
		 * ramsey-uuid в STUB-BIN-SO-TEST умирали на первой записи в поток. */
		bool persisted = true;

		if (in_memory) {
			// Буфер уже обновлён выше; сохранять некуда.
		} else if (Z_TYPE(s->persist) != IS_UNDEF) {
			persisted = call_user_function(NULL, NULL, &s->persist, &ret, 1, &arg) == SUCCESS
				&& Z_TYPE(ret) != IS_FALSE;
		} else {
			// Фолбэк: fs.putContent(owner_path, data).
			zval path_arg, data_arg, put_ret;

			ZVAL_STR_COPY(&path_arg, s->owner_path);
			ZVAL_COPY(&data_arg, &arg);
			ZVAL_UNDEF(&put_ret);
			persisted = zend_call_method(
				Z_OBJ(s->owner_fs), NULL, NULL,
				"putContent", sizeof("putContent") - 1,
				&put_ret, 2, &path_arg, &data_arg
			) != NULL && Z_TYPE(put_ret) != IS_FALSE && Z_TYPE(put_ret) != IS_NULL;
			zval_ptr_dtor(&path_arg);
			zval_ptr_dtor(&data_arg);
			if (Z_TYPE(put_ret) != IS_UNDEF) {
				zval_ptr_dtor(&put_ret);
			}
		}
		zval_ptr_dtor(&arg);
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		if (!persisted) {
			RETURN_LONG(0);
		}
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

/* whence опционален и по умолчанию SEEK_SET — как в эталоне
 * ContentStream::seek(int $offset, int $whence = SEEK_SET). С двумя
 * обязательными аргументами ломался любой вызов fseek($h, $offset) без
 * третьего параметра: PSR-7 Stream::seek передаёт whence только при явном
 * указании, и guzzle-psr7 падал с ArgumentCountError на каждом seek.
 *
 * Значение по умолчанию в arginfo не указывается: для константы SEEK_SET
 * ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE подставлял строку в таблицу
 * аргументов, и загрузка расширения ломалась. Умолчание задаётся в самом
 * методе (SEEK_SET в объявлении переменной). */
ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_seek, 0, 1, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, offset, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO(0, whence, IS_LONG, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, seek)
{
	zend_long offset, whence = SEEK_SET;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_LONG(offset)
		Z_PARAM_OPTIONAL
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
	// Поток поверх внешнего источника (backing): содержимое подтягивается
	// здесь, один раз, и дальше read() идёт по backing_cache. Без этого
	// каждый read дёргал readRange заново, а тест ждёт ровно один вызов
	// после seek(0).
	if (!s->backing_cache && Z_TYPE(s->read_range) != IS_UNDEF && s->size > 0) {
		zval args[2], ret;

		ZVAL_LONG(&args[0], 0);
		ZVAL_LONG(&args[1], s->size);
		ZVAL_UNDEF(&ret);
		call_user_function(NULL, NULL, &s->read_range, &ret, 2, args);
		if (Z_TYPE(ret) == IS_STRING) {
			s->backing_cache = zend_string_copy(Z_STR(ret));
		}
		if (Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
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

	if (Z_TYPE(s->persist) != IS_UNDEF || Z_TYPE(s->persist_append) != IS_UNDEF) {
		RETURN_TRUE;
	}
	// Поток из of()/open() живёт в памяти или пишет через owner_fs: замыканий
	// нет, но писать можно. Раньше проверялись только persist-замыкания, и
	// isWritable() для 'r+'/'w+' возвращал false.
	if (!s->mode || s->closed) {
		RETURN_FALSE;
	}
	// 'r' сам по себе только читает: писать можно при '+' или с 'w'/'a'/'x'/'c'.
	RETURN_BOOL(strchr(ZSTR_VAL(s->mode), '+') != NULL
		|| strchr(ZSTR_VAL(s->mode), 'w') != NULL
		|| strchr(ZSTR_VAL(s->mode), 'a') != NULL
		|| strchr(ZSTR_VAL(s->mode), 'x') != NULL
		|| strchr(ZSTR_VAL(s->mode), 'c') != NULL);
}

PHP_METHOD(raidkon_ufsr_content_stream, isSeekable)
{
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_content_stream, flush)
{
}

/* --- Методы контракта StreamInterface -----------------------------------
 *
 * Раньше здесь было 15 методов из 42, которые требует интерфейс. Класс при
 * этом объявлен реализующим StreamInterface — интерфейс в C регистрируется
 * без списка методов, поэтому недостача не ловилась ни компилятором, ни при
 * загрузке. Проявлялась она уже в рантайме: «Couldn't find implementation
 * for method ...ContentStream::isBinary», и весь прогон падал с exit 255.
 *
 * Семантика повторяет эталон ContentStream.inc: у этого класса почти все
 * оставшиеся методы — константы или работа с полями (position/size/mode).
 */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_str, 0, 0, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_bool, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_long, 0, 0, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_mixed, 0, 0, IS_MIXED, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_cs_stream_type, 0, 0, raidkon\\unified\\polyfill\\stream\\enums\\StreamType, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_OBJ_INFO_EX(arginfo_raidkon_ufsr_cs_stat, 0, 0, raidkon\\unified\\fs\\interfaces\\StatInfoInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_set_blocking, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, blocking, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_set_read_timeout, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, seconds, IS_LONG, 0)
	ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, microseconds, IS_LONG, 0, "0")
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_set_int, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, size, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_ufsr_cs_lock, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_INFO(0, operation)
ZEND_END_ARG_INFO()

PHP_METHOD(raidkon_ufsr_content_stream, isBinary)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(s->mode && strchr(ZSTR_VAL(s->mode), 'b') != NULL);
}

PHP_METHOD(raidkon_ufsr_content_stream, isBlocking)
{
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_content_stream, isTimedOut)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_content_stream, isTty)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_content_stream, isLocal)
{
	RETURN_TRUE;
}

PHP_METHOD(raidkon_ufsr_content_stream, supportsLock)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_content_stream, lock)
{
	zval *operation;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(operation)
	ZEND_PARSE_PARAMETERS_END();

	(void) operation;
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_content_stream, unlock)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_content_stream, isClosed)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(s->closed);
}

PHP_METHOD(raidkon_ufsr_content_stream, shouldCloseHandlerWhenResourceCloses)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(!s->closed);
}

PHP_METHOD(raidkon_ufsr_content_stream, isReadableForSelect)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	/* isReadable() && !eof(): после закрытия и на конце данных селект
	 * должен сразу сказать «нет», иначе цикл чтения залипает. */
	bool readable = s->mode
		&& (strchr(ZSTR_VAL(s->mode), 'r') != NULL || strchr(ZSTR_VAL(s->mode), '+') != NULL);

	RETURN_BOOL(readable && !s->closed && s->position < s->size);
}

PHP_METHOD(raidkon_ufsr_content_stream, isWritableForSelect)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_BOOL(!s->closed);
}

PHP_METHOD(raidkon_ufsr_content_stream, isExceptForSelect)
{
	RETURN_FALSE;
}

PHP_METHOD(raidkon_ufsr_content_stream, getUnreadBytes)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));
	int left = s->size - s->position;

	RETURN_LONG(left > 0 ? left : 0);
}

PHP_METHOD(raidkon_ufsr_content_stream, getChunkSize)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(s->chunk_size);
}

PHP_METHOD(raidkon_ufsr_content_stream, getReadBuffer)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(s->read_buffer);
}

PHP_METHOD(raidkon_ufsr_content_stream, getWriteBuffer)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(s->write_buffer_size);
}

PHP_METHOD(raidkon_ufsr_content_stream, getReadTimeoutSeconds)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(s->read_timeout_seconds);
}

PHP_METHOD(raidkon_ufsr_content_stream, getReadTimeoutMicroseconds)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	RETURN_LONG(s->read_timeout_microseconds);
}

PHP_METHOD(raidkon_ufsr_content_stream, setBlocking)
{
	zend_bool blocking;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_BOOL(blocking)
	ZEND_PARSE_PARAMETERS_END();

	/* Поток поверх UFSR всегда синхронный: блокировка ничего не меняет. */
	(void) blocking;
}

PHP_METHOD(raidkon_ufsr_content_stream, setReadTimeout)
{
	zend_long seconds, microseconds = 0;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_LONG(seconds)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(microseconds)
	ZEND_PARSE_PARAMETERS_END();

	s->read_timeout_seconds = (int) seconds;
	s->read_timeout_microseconds = (int) microseconds;
}

PHP_METHOD(raidkon_ufsr_content_stream, setChunkSize)
{
	zend_long size;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	s->chunk_size = (int) size;
}

PHP_METHOD(raidkon_ufsr_content_stream, setReadBuffer)
{
	zend_long size;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	s->read_buffer = (int) size;
}

PHP_METHOD(raidkon_ufsr_content_stream, setWriteBuffer)
{
	zend_long size;
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(size)
	ZEND_PARSE_PARAMETERS_END();

	s->write_buffer_size = (int) size;
}

PHP_METHOD(raidkon_ufsr_content_stream, getWrapperType)
{
	RETURN_STRING("raidkon.unified");
}

PHP_METHOD(raidkon_ufsr_content_stream, getWrapperData)
{
	RETURN_NULL();
}

PHP_METHOD(raidkon_ufsr_content_stream, getMediaType)
{
	RETURN_NULL();
}

PHP_METHOD(raidkon_ufsr_content_stream, getStreamType)
{
	zend_object *case_obj = zend_enum_get_case_cstr(raidkon_unified_stream_type_ce, "RaidkonUnified");

	if (!case_obj) {
		RETURN_NULL();
	}

	/* RETURN_OBJ_COPY обязателен: zend_enum_get_case_cstr отдаёт объект из
	 * таблицы констант класса и владение им не передаёт. С ZVAL_OBJ/RETURN_OBJ
	 * refcount общего кейса уменьшался бы на каждом вызове, и после
	 * нескольких обращений объект освободился бы, оставшись в таблице. */
	RETURN_OBJ_COPY(case_obj);
}

PHP_METHOD(raidkon_ufsr_content_stream, getStat)
{
	raidkon_ufsr_content_stream_object *s = raidkon_ufsr_content_stream_from_obj(Z_OBJ_P(getThis()));
	zend_object *st;

	if (s->closed) {
		RETURN_NULL();
	}
	if (!raidkon_fs_stat_info_ce) {
		RETURN_NULL();
	}

	object_init_ex(return_value, raidkon_fs_stat_info_ce);
	st = Z_OBJ_P(return_value);

	/* Свойства StatInfo — обычные long-свойства readonly-класса; конструктор
	 * в C лишь раскладывает их по именам. Устанавливаем их напрямую: вызов
	 * конструктора потребовал бы 13 аргументов, а zend_call_method_*
	 * вариантов больше двух в libphp нет. */
#define RAIDKON_UFSR_CS_SET_STAT_PROP(name, value) \
	zend_update_property_long(raidkon_fs_stat_info_ce, st, name, sizeof(name) - 1, (zend_long) (value))

	RAIDKON_UFSR_CS_SET_STAT_PROP("dev", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("ino", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("mode", 0100644);
	RAIDKON_UFSR_CS_SET_STAT_PROP("nlink", 1);
	RAIDKON_UFSR_CS_SET_STAT_PROP("uid", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("gid", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("rdev", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("size", s->size);
	RAIDKON_UFSR_CS_SET_STAT_PROP("atime", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("mtime", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("ctime", 0);
	RAIDKON_UFSR_CS_SET_STAT_PROP("blksize", 4096);
	RAIDKON_UFSR_CS_SET_STAT_PROP("blocks", (s->size + 511) / 512);

#undef RAIDKON_UFSR_CS_SET_STAT_PROP

	if (EG(exception)) {
		zval_ptr_dtor(return_value);
		RETURN_THROWS();
	}
}

static const zend_function_entry raidkon_ufsr_content_stream_methods[] = {
	ZEND_ME(raidkon_ufsr_content_stream, readOnly, arginfo_raidkon_ufsr_cs_readOnly, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, readWrite, arginfo_raidkon_ufsr_cs_readWrite, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
	ZEND_ME(raidkon_ufsr_content_stream, backing, arginfo_raidkon_ufsr_cs_backing, ZEND_ACC_PUBLIC|ZEND_ACC_STATIC)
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
	ZEND_ME(raidkon_ufsr_content_stream, isBinary, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isBlocking, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isTimedOut, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isTty, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isLocal, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, supportsLock, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, lock, arginfo_raidkon_ufsr_cs_lock, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, unlock, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isClosed, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, shouldCloseHandlerWhenResourceCloses, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isReadableForSelect, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isWritableForSelect, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, isExceptForSelect, arginfo_raidkon_ufsr_cs_bool, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getUnreadBytes, arginfo_raidkon_ufsr_cs_long, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getChunkSize, arginfo_raidkon_ufsr_cs_long, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getReadBuffer, arginfo_raidkon_ufsr_cs_long, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getWriteBuffer, arginfo_raidkon_ufsr_cs_long, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getReadTimeoutSeconds, arginfo_raidkon_ufsr_cs_long, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getReadTimeoutMicroseconds, arginfo_raidkon_ufsr_cs_long, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, setBlocking, arginfo_raidkon_ufsr_cs_set_blocking, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, setReadTimeout, arginfo_raidkon_ufsr_cs_set_read_timeout, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, setChunkSize, arginfo_raidkon_ufsr_cs_set_int, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, setReadBuffer, arginfo_raidkon_ufsr_cs_set_int, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, setWriteBuffer, arginfo_raidkon_ufsr_cs_set_int, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getWrapperType, arginfo_raidkon_ufsr_cs_str, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getWrapperData, arginfo_raidkon_ufsr_cs_mixed, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getMediaType, arginfo_raidkon_ufsr_cs_str, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getStreamType, arginfo_raidkon_ufsr_cs_stream_type, ZEND_ACC_PUBLIC)
	ZEND_ME(raidkon_ufsr_content_stream, getStat, arginfo_raidkon_ufsr_cs_stat, ZEND_ACC_PUBLIC)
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