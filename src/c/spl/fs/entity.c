#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_NS "raidkon\\unified\\fs"

zend_class_entry *raidkon_fs_entity_ce;
zend_class_entry *raidkon_fs_entity_info_ce;
zend_class_entry *raidkon_fs_finder_ce;

typedef struct {
	zval path;
	zend_object std;
} raidkon_fs_entity_info_object;

typedef struct {
	zval path;
	zval fs;
	zend_object std;
} raidkon_fs_entity_object;

static zend_object_handlers raidkon_fs_entity_handlers;

static inline raidkon_fs_entity_object *raidkon_fs_entity_from_obj(zend_object *obj)
{
	return (raidkon_fs_entity_object *)((char *)obj - XtOffsetOf(raidkon_fs_entity_object, std));
}

/* --- Делегирование в FS -------------------------------------------------
 *
 * В эталоне php-inc/fs/Entity.inc почти все операции (getContent, putContent,
 * open, hash, setChmod/Chown/Chgrp, touch, unlink, mkdir, rmdir, renameTo,
 * copyTo, linkTo, symlinkTo, realpath) — тонкие делегаты в $this->fs: класс
 * Entity только хранит путь и находит для него FS, а правила живут в
 * провайдере. Здесь сделано то же самое: C-класс не переписывает логику
 * UFSR, а зовёт соответствующий метод C-реализации FS.
 *
 * guard()/guardedBool() из эталона воспроизводятся в raidkon_fs_entity_call:
 * если правило FS заглушено (Rule::isMuted(Rule::FS)), исключение не выходит
 * наружу, а даёт null. Иначе исключение остаётся взведённым.
 */

/* raidkon_fs_entity_path_str кладёт путь сущности в out строкой.
 * Возвращает 0, если сущность не инициализирована или getPath не отдал
 * строку; тогда out уже освобождён и трогать его нельзя. */
static bool raidkon_fs_entity_path_str(raidkon_fs_entity_object *entity, zval *out)
{
	ZVAL_UNDEF(out);
	if (Z_ISUNDEF(entity->path)) {
		return 0;
	}

	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getPath", out);
	if (EG(exception) || Z_TYPE_P(out) != IS_STRING) {
		if (Z_TYPE_P(out) != IS_UNDEF) {
			zval_ptr_dtor(out);
		}
		return 0;
	}

	return 1;
}

/* raidkon_fs_entity_call зовёт метод FS с семантикой guarded() из эталона.
 *
 * retval: результат метода, либо UNDEF при неустранённом исключении, либо
 * NULL, если исключение заглушено правилом FS. */
static void raidkon_fs_entity_call(
	raidkon_fs_entity_object *entity,
	const char *method,
	zval *args,
	uint32_t argc,
	zval *retval
)
{
	ZVAL_UNDEF(retval);
	if (Z_ISUNDEF(entity->fs)) {
		ZVAL_NULL(retval);
		return;
	}

	/* Вызов через zend_call_method_with_N_params, а не call_user_function.
	 *
	 * call_user_function с объектом и именем метода здесь падал SIGSEGV
	 * внутри самой функции: он рассчитан на вызов по function_name в
	 * таблице функций, а для метода объекта требуется отдельная ветка
	 * разрешения. Все существующие методы этого класса (getInfo, exists,
	 * basename) вызывают FS именно через zend_call_method_with_N_params —
	 * используем тот же путь, что уже проверен в проекте. */
	switch (argc) {
		case 0:
			zend_call_method_with_0_params(
				Z_OBJ(entity->fs), Z_OBJCE(entity->fs), NULL, method, retval);
			break;
		case 1:
			zend_call_method_with_1_params(
				Z_OBJ(entity->fs), Z_OBJCE(entity->fs), NULL, method, retval, &args[0]);
			break;
		case 2:
			zend_call_method_with_2_params(
				Z_OBJ(entity->fs), Z_OBJCE(entity->fs), NULL, method, retval,
				&args[0], &args[1]);
			break;
		case 3:
			/* Своего варианта на 3 аргумента в libphp нет — берём
			 * совместимый хелпер проекта, тот же, что в dispatch. */
			raidkon_zend_call_method_with_3_params(
				Z_OBJ(entity->fs), Z_OBJCE(entity->fs), NULL, method, retval,
				&args[0], &args[1], &args[2]);
			break;
		default:
			ZVAL_NULL(retval);
			return;
	}

	if (!EG(exception)) {
		return;
	}

	if (raidkon_spl_fs_rule_is_muted_fs()) {
		zend_clear_exception();
		if (Z_TYPE_P(retval) != IS_UNDEF) {
			zval_ptr_dtor(retval);
		}
		ZVAL_NULL(retval);
		return;
	}

	if (Z_TYPE_P(retval) != IS_UNDEF) {
		zval_ptr_dtor(retval);
	}
	ZVAL_UNDEF(retval);
}

/* raidkon_fs_entity_finish_bool завершает метод с результатом ?bool:
 * null остаётся null, остальное приводится к bool, как guardedBool(). */
static void raidkon_fs_entity_finish_bool(zval *ret, zval *return_value)
{
	if (Z_TYPE_P(ret) == IS_UNDEF) {
		if (EG(exception)) {
			ZVAL_UNDEF(return_value);
			return;
		}
		ZVAL_NULL(return_value);
		return;
	}
	if (Z_TYPE_P(ret) == IS_NULL) {
		ZVAL_NULL(return_value);
		return;
	}

	bool ok = zend_is_true(ret);
	zval_ptr_dtor(ret);
	ZVAL_BOOL(return_value, ok);
}

/* raidkon_fs_entity_path_args готовит аргументы «путь + необязательный
 * второй» и вызывает метод. Возвращает argc, который вызывающий обязан
 * освободить через raidkon_fs_entity_release_args.
 *
 * 0 — путь получить не удалось (return_value уже выставлен в null). */
static uint32_t raidkon_fs_entity_path_args(
	raidkon_fs_entity_object *entity,
	zval *second,
	zval *args
)
{
	zval path;

	if (!raidkon_fs_entity_path_str(entity, &path)) {
		return 0;
	}

	ZVAL_COPY_VALUE(&args[0], &path);
	if (second != NULL) {
		ZVAL_COPY(&args[1], second);
		return 2;
	}

	return 1;
}

static void raidkon_fs_entity_release_args(zval *args, uint32_t argc)
{
	for (uint32_t i = 0; i < argc; i++) {
		zval_ptr_dtor(&args[i]);
	}
}

static zend_object *raidkon_fs_entity_create_obj(zend_class_entry *ce)
{
	raidkon_fs_entity_object *obj = zend_object_alloc(sizeof(raidkon_fs_entity_object), ce);

	zend_object_std_init(&obj->std, ce);
	object_properties_init(&obj->std, ce);
	ZVAL_UNDEF(&obj->path);
	ZVAL_UNDEF(&obj->fs);
	obj->std.handlers = &raidkon_fs_entity_handlers;

	return &obj->std;
}

static void raidkon_fs_entity_free_obj(zend_object *obj)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(obj);

	if (!Z_ISUNDEF(entity->path)) {
		zval_ptr_dtor(&entity->path);
	}
	if (!Z_ISUNDEF(entity->fs)) {
		zval_ptr_dtor(&entity->fs);
	}
	zend_object_std_dtor(obj);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_entity_ctor, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, path, raidkon\\unified\\fs\\interfaces\\PathInterface, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Entity, __construct)
{
	zval *path;
	zval args[1];
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	if (!Z_ISUNDEF(entity->path)) {
		zval_ptr_dtor(&entity->path);
	}
	ZVAL_COPY(&entity->path, path);

	ZVAL_COPY(&args[0], path);
	if (raidkon_spl_fs_call_static_method(raidkon_fs_fs_registry_ce, "resolve", args, 1, &entity->fs) != SUCCESS) {
		zval_ptr_dtor(&args[0]);
		RETURN_THROWS();
	}
	zval_ptr_dtor(&args[0]);
}

PHP_METHOD(Entity, __toString)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_ISUNDEF(entity->path)) {
		RETURN_EMPTY_STRING();
	}
	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getPath", return_value);
}

PHP_METHOD(Entity, getPath)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_ISUNDEF(entity->path)) {
		RETURN_NULL();
	}
	RETURN_OBJ_COPY(Z_OBJ(entity->path));
}

PHP_METHOD(Entity, getInfo)
{
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_str;

	if (Z_ISUNDEF(entity->fs) || Z_ISUNDEF(entity->path)) {
		RETURN_NULL();
	}
	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getPath", &path_str);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_1_params(
		Z_OBJ(entity->fs), Z_OBJCE(entity->fs), NULL, "getInfo", return_value, &path_str);
	zval_ptr_dtor(&path_str);
}

PHP_METHOD(Entity, exists)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "exists", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isFile)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isFile", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isDir)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isDir", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isLink)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isLink", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isReadable)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isReadable", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isWritable)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isWritable", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, isExecutable)
{
	zval info;

	zend_call_method_with_0_params(
		Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, "isExecutable", return_value);
	zval_ptr_dtor(&info);
}

PHP_METHOD(Entity, basename)
{
	zend_string *suffix = NULL;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_info, basename_zv;
	zend_string *basename;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR_OR_NULL(suffix)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_ISUNDEF(entity->path)) {
		RETURN_EMPTY_STRING();
	}

	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getInfo", &path_info);
	if (EG(exception) || Z_TYPE(path_info) != IS_OBJECT) {
		zval_ptr_dtor(&path_info);
		RETURN_EMPTY_STRING();
	}

	zend_call_method_with_0_params(
		Z_OBJ(path_info), Z_OBJCE(path_info), NULL, "getBasename", &basename_zv);
	zval_ptr_dtor(&path_info);
	if (EG(exception) || Z_TYPE(basename_zv) != IS_STRING) {
		zval_ptr_dtor(&basename_zv);
		RETURN_EMPTY_STRING();
	}

	basename = Z_STR(basename_zv);
	if (suffix && ZSTR_LEN(suffix) > 0 && ZSTR_LEN(basename) >= ZSTR_LEN(suffix)
		&& memcmp(ZSTR_VAL(basename) + ZSTR_LEN(basename) - ZSTR_LEN(suffix), ZSTR_VAL(suffix), ZSTR_LEN(suffix)) == 0) {
		RETVAL_STRINGL(ZSTR_VAL(basename), ZSTR_LEN(basename) - ZSTR_LEN(suffix));
		zval_ptr_dtor(&basename_zv);
		return;
	}

	RETURN_COPY_VALUE(&basename_zv);
}

/* --- Методы контракта EntityInterface -----------------------------------
 *
 * Раньше здесь было 12 методов из 26, которые требует интерфейс. Класс при
 * этом объявлен реализующим EntityInterface — интерфейс в C регистрируется
 * без списка методов, поэтому недостача не ловилась ни компилятором, ни при
 * загрузке.
 *
 * Следствие было тяжёлым: bootstrap считал fs-слой загруженным (класс уже
 * объявлен) и не подключал php-inc/fs/Entity.inc, где эти методы есть. В
 * результате rename()/move() падали с «unknown reason», а putContent шёл в
 * обход ожидаемого пути.
 *
 * Реализация — делегаты в FS, как в эталоне: логика остаётся в C-провайдере
 * UFSR, здесь только проброс с сохранением семантики guarded()/guardedBool().
 */

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_fs_entity_get_content, 0, 0, IS_STRING, 1)
	ZEND_ARG_OBJ_INFO(0, option, raidkon\\unified\\fs\\interfaces\\ReadOptionInterface, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_fs_entity_any, 0, 0, 0)
	ZEND_ARG_INFO(0, arg)
ZEND_END_ARG_INFO()

/* Метод «путь → ?bool», где единственный необязательный аргумент любого типа
 * (context/option). Покрывает unlink, rmdir, mkdir. */
#define RAIDKON_FS_ENTITY_BOOL_METHOD(mname, fsname)                                   \
	PHP_METHOD(Entity, mname)                                                          \
	{                                                                                  \
		zval *arg = NULL;                                                              \
		zval args[2];                                                                  \
		zval ret;                                                                      \
		raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS)); \
		uint32_t argc;                                                                 \
		ZEND_PARSE_PARAMETERS_START(0, 1)                                              \
			Z_PARAM_OPTIONAL                                                           \
			Z_PARAM_ZVAL_OR_NULL(arg)                                                  \
		ZEND_PARSE_PARAMETERS_END();                                                    \
		argc = raidkon_fs_entity_path_args(entity, arg, args);                          \
		if (argc == 0) {                                                               \
			RETURN_NULL();                                                             \
		}                                                                              \
		raidkon_fs_entity_call(entity, fsname, args, argc, &ret);                       \
		raidkon_fs_entity_release_args(args, argc);                                     \
		raidkon_fs_entity_finish_bool(&ret, return_value);                              \
	}

RAIDKON_FS_ENTITY_BOOL_METHOD(unlink, "unlink")
RAIDKON_FS_ENTITY_BOOL_METHOD(rmdir, "rmdir")
RAIDKON_FS_ENTITY_BOOL_METHOD(mkdir, "mkdir")

PHP_METHOD(Entity, getContent)
{
	zval *option = NULL;
	zval args[2];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	uint32_t argc;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL_OR_NULL(option)
	ZEND_PARSE_PARAMETERS_END();

	argc = raidkon_fs_entity_path_args(entity, option, args);
	if (argc == 0) {
		RETURN_NULL();
	}
	raidkon_fs_entity_call(entity, "getContent", args, argc, &ret);
	raidkon_fs_entity_release_args(args, argc);
	if (Z_TYPE(ret) == IS_UNDEF) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(Entity, putContent)
{
	zend_string *data;
	zval *option = NULL;
	zval args[3];
	zval data_zv;
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	uint32_t argc;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(data)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL_OR_NULL(option)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	ZVAL_STR_COPY(&data_zv, data);
	ZVAL_COPY_VALUE(&args[1], &data_zv);
	argc = 2;
	if (option != NULL) {
		ZVAL_COPY(&args[2], option);
		argc = 3;
	}
	raidkon_fs_entity_call(entity, "putContent", args, argc, &ret);
	raidkon_fs_entity_release_args(args, argc);
	if (Z_TYPE(ret) == IS_UNDEF) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(Entity, open)
{
	zend_string *mode;
	zval *option = NULL;
	zval args[3];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	uint32_t argc;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(mode)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL_OR_NULL(option)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	ZVAL_STR_COPY(&args[1], mode);
	argc = 2;
	if (option != NULL) {
		ZVAL_COPY(&args[2], option);
		argc = 3;
	}
	raidkon_fs_entity_call(entity, "open", args, argc, &ret);
	raidkon_fs_entity_release_args(args, argc);
	if (Z_TYPE(ret) == IS_UNDEF) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(Entity, hash)
{
	zend_string *algorithm;
	zval *option = NULL;
	zval args[3];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	uint32_t argc;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_STR(algorithm)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL_OR_NULL(option)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	ZVAL_STR_COPY(&args[1], algorithm);
	argc = 2;
	if (option != NULL) {
		ZVAL_COPY(&args[2], option);
		argc = 3;
	}
	raidkon_fs_entity_call(entity, "hash", args, argc, &ret);
	raidkon_fs_entity_release_args(args, argc);
	if (Z_TYPE(ret) == IS_UNDEF) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&ret);
}

PHP_METHOD(Entity, setChmod)
{
	zend_long permissions;
	zval args[2];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_LONG(permissions)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	ZVAL_LONG(&args[1], permissions);
	raidkon_fs_entity_call(entity, "setChmod", args, 2, &ret);
	zval_ptr_dtor(&args[0]);
	raidkon_fs_entity_finish_bool(&ret, return_value);
}

PHP_METHOD(Entity, setChown)
{
	zval *user;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(user)
	ZEND_PARSE_PARAMETERS_END();

	{
		zval args[2];
		zval ret;
		raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

		if (!raidkon_fs_entity_path_str(entity, &args[0])) {
			RETURN_NULL();
		}
		ZVAL_COPY(&args[1], user);
		raidkon_fs_entity_call(entity, "setChown", args, 2, &ret);
		raidkon_fs_entity_release_args(args, 2);
		raidkon_fs_entity_finish_bool(&ret, return_value);
	}
}

PHP_METHOD(Entity, setChgrp)
{
	zval *group;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(group)
	ZEND_PARSE_PARAMETERS_END();

	{
		zval args[2];
		zval ret;
		raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

		if (!raidkon_fs_entity_path_str(entity, &args[0])) {
			RETURN_NULL();
		}
		ZVAL_COPY(&args[1], group);
		raidkon_fs_entity_call(entity, "setChgrp", args, 2, &ret);
		raidkon_fs_entity_release_args(args, 2);
		raidkon_fs_entity_finish_bool(&ret, return_value);
	}
}

PHP_METHOD(Entity, touch)
{
	zval args[3];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	uint32_t argc;
	zval *mtime = NULL;
	zval *atime = NULL;

	ZEND_PARSE_PARAMETERS_START(0, 2)
		Z_PARAM_OPTIONAL
		Z_PARAM_ZVAL_OR_NULL(mtime)
		Z_PARAM_ZVAL_OR_NULL(atime)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	/* Как в эталоне: touch(path, mtime, atime), причём null — допустимое
	 * значение (FS сам решает, что делать с отсутствующим временем). */
	if (mtime != NULL) {
		ZVAL_COPY(&args[1], mtime);
	} else {
		ZVAL_NULL(&args[1]);
	}
	argc = 2;
	if (atime != NULL) {
		ZVAL_COPY(&args[2], atime);
		argc = 3;
	}

	raidkon_fs_entity_call(entity, "touch", args, argc, &ret);
	raidkon_fs_entity_release_args(args, argc);
	raidkon_fs_entity_finish_bool(&ret, return_value);
}

/* Метод «источник → приёмник»: приёмник приходит EntityInterface, а FS ждёт
 * строку — путь берётся через getPath()->getPath(), в точности как эталон. */
#define RAIDKON_FS_ENTITY_TWO_PATH_METHOD(mname, fsname)                               \
	PHP_METHOD(Entity, mname)                                                          \
	{                                                                                  \
		zval *destination;                                                             \
		zval *context = NULL;                                                          \
		zval dst_path;                                                                 \
		zval args[3];                                                                  \
		zval ret;                                                                      \
		raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS)); \
		uint32_t argc;                                                                 \
		ZEND_PARSE_PARAMETERS_START(1, 2)                                              \
			Z_PARAM_OBJECT_OF_CLASS(destination, raidkon_fs_entity_interface_ce)        \
			Z_PARAM_OPTIONAL                                                           \
			Z_PARAM_ZVAL_OR_NULL(context)                                              \
		ZEND_PARSE_PARAMETERS_END();                                                    \
		if (!raidkon_fs_entity_path_str(entity, &args[0])) {                            \
			RETURN_NULL();                                                             \
		}                                                                              \
		zend_call_method_with_0_params(                                                \
			Z_OBJ_P(destination), Z_OBJCE_P(destination), NULL, "getPath", &dst_path);   \
		if (EG(exception) || Z_TYPE(dst_path) != IS_OBJECT) {                           \
			zval_ptr_dtor(&args[0]);                                                    \
			if (Z_TYPE(dst_path) != IS_UNDEF) {                                         \
				zval_ptr_dtor(&dst_path);                                                \
			}                                                                           \
			RETURN_THROWS();                                                            \
		}                                                                              \
		zend_call_method_with_0_params(                                                 \
			Z_OBJ(dst_path), Z_OBJCE(dst_path), NULL, "getPath", &args[1]);              \
		zval_ptr_dtor(&dst_path);                                                       \
		if (EG(exception) || Z_TYPE(args[1]) != IS_STRING) {                            \
			zval_ptr_dtor(&args[0]);                                                    \
			if (Z_TYPE(args[1]) != IS_UNDEF) {                                          \
				zval_ptr_dtor(&args[1]);                                                 \
			}                                                                           \
			RETURN_THROWS();                                                            \
		}                                                                              \
		argc = 2;                                                                      \
		if (context != NULL) {                                                         \
			ZVAL_COPY(&args[2], context);                                              \
			argc = 3;                                                                  \
		}                                                                              \
		raidkon_fs_entity_call(entity, fsname, args, argc, &ret);                        \
		raidkon_fs_entity_release_args(args, argc);                                      \
		raidkon_fs_entity_finish_bool(&ret, return_value);                               \
	}

RAIDKON_FS_ENTITY_TWO_PATH_METHOD(renameTo, "renameTo")
RAIDKON_FS_ENTITY_TWO_PATH_METHOD(copyTo, "copyTo")
RAIDKON_FS_ENTITY_TWO_PATH_METHOD(linkTo, "linkTo")

PHP_METHOD(Entity, symlinkTo)
{
	zend_string *target;
	zval args[2];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(target)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	ZVAL_STR_COPY(&args[1], target);
	raidkon_fs_entity_call(entity, "symlinkTo", args, 2, &ret);
	raidkon_fs_entity_release_args(args, 2);
	raidkon_fs_entity_finish_bool(&ret, return_value);
}

PHP_METHOD(Entity, realpath)
{
	zval args[1];
	zval ret;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(0, 0)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_entity_path_str(entity, &args[0])) {
		RETURN_NULL();
	}
	raidkon_fs_entity_call(entity, "realpath", args, 1, &ret);
	zval_ptr_dtor(&args[0]);

	if (Z_TYPE(ret) == IS_UNDEF) {
		RETURN_THROWS();
	}
	if (Z_TYPE(ret) != IS_STRING || Z_STRLEN(ret) == 0) {
		if (Z_TYPE(ret) != IS_STRING && Z_TYPE(ret) != IS_NULL && Z_TYPE(ret) != IS_UNDEF) {
			zval_ptr_dtor(&ret);
		}
		RETURN_NULL();
	}

	{
		zval resolved;
		if (raidkon_spl_fs_call_static_method(raidkon_fs_alias_registry_ce, "resolve", &ret, 1, &resolved) != SUCCESS) {
			zval_ptr_dtor(&ret);
			RETURN_THROWS();
		}
		zval_ptr_dtor(&ret);
		RETURN_COPY_VALUE(&resolved);
	}
}

/* Методы, делегирующие в EntityInfo: вся логика в getInfo(). */
#define RAIDKON_FS_ENTITY_INFO_METHOD(mname)                                           \
	PHP_METHOD(Entity, mname)                                                          \
	{                                                                                  \
		zval info;                                                                     \
		zend_call_method_with_0_params(                                                \
			Z_OBJ_P(ZEND_THIS), Z_OBJCE_P(ZEND_THIS), NULL, "getInfo", &info);          \
		if (EG(exception)) {                                                           \
			RETURN_THROWS();                                                           \
		}                                                                              \
		if (Z_TYPE(info) != IS_OBJECT) {                                               \
			zval_ptr_dtor(&info);                                                      \
			RETURN_NULL();                                                             \
		}                                                                              \
		zend_call_method_with_0_params(Z_OBJ(info), Z_OBJCE(info), NULL, #mname, return_value); \
		zval_ptr_dtor(&info);                                                          \
	}

RAIDKON_FS_ENTITY_INFO_METHOD(getStat)
RAIDKON_FS_ENTITY_INFO_METHOD(getLstat)
RAIDKON_FS_ENTITY_INFO_METHOD(getMimeContentType)
RAIDKON_FS_ENTITY_INFO_METHOD(getLinkTarget)
RAIDKON_FS_ENTITY_INFO_METHOD(getLinkInfo)

PHP_METHOD(Entity, dirname)
{
	zend_long levels = 1;
	raidkon_fs_entity_object *entity = raidkon_fs_entity_from_obj(Z_OBJ_P(ZEND_THIS));
	zval path_info;
	zval levels_zv;

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_LONG(levels)
	ZEND_PARSE_PARAMETERS_END();

	if (Z_ISUNDEF(entity->path)) {
		RETURN_EMPTY_STRING();
	}
	zend_call_method_with_0_params(
		Z_OBJ(entity->path), Z_OBJCE(entity->path), NULL, "getInfo", &path_info);
	if (EG(exception) || Z_TYPE(path_info) != IS_OBJECT) {
		zval_ptr_dtor(&path_info);
		RETURN_EMPTY_STRING();
	}
	ZVAL_LONG(&levels_zv, levels);
	zend_call_method_with_1_params(
		Z_OBJ(path_info), Z_OBJCE(path_info), NULL, "getDirname", return_value, &levels_zv);
	zval_ptr_dtor(&path_info);
	if (EG(exception)) {
		RETURN_THROWS();
	}
	if (Z_TYPE_P(return_value) != IS_STRING) {
		if (Z_TYPE_P(return_value) != IS_UNDEF) {
			zval_ptr_dtor(return_value);
		}
		RETURN_EMPTY_STRING();
	}
}

static const zend_function_entry raidkon_fs_entity_methods[] = {
	PHP_ME(Entity, __construct, arginfo_raidkon_fs_entity_ctor, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, __toString, arginfo_raidkon_spl_fs_to_string, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getPath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getInfo, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, exists, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isFile, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isDir, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isLink, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isReadable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isWritable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, isExecutable, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, basename, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getContent, arginfo_raidkon_fs_entity_get_content, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, putContent, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, open, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, hash, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, setChmod, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, setChown, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, setChgrp, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, touch, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, unlink, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, mkdir, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, rmdir, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, renameTo, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, copyTo, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, linkTo, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, symlinkTo, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, realpath, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getStat, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getLstat, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getMimeContentType, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getLinkTarget, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, getLinkInfo, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(Entity, dirname, arginfo_raidkon_fs_entity_any, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(EntityInfo, __construct)
{
	zval *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(path, raidkon_fs_path_interface_ce)
	ZEND_PARSE_PARAMETERS_END();

	(void) path;
}

static const zend_function_entry raidkon_fs_entity_info_methods[] = {
	PHP_ME(EntityInfo, __construct, arginfo_raidkon_fs_entity_ctor, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(Finder, create)
{
	object_init_ex(return_value, raidkon_fs_finder_ce);
}

static const zend_function_entry raidkon_fs_finder_methods[] = {
	PHP_ME(Finder, create, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_entity_minit(void)
{
	zend_class_entry ce;

	raidkon_fs_entity_handlers = *zend_get_std_object_handlers();
	raidkon_fs_entity_handlers.offset = XtOffsetOf(raidkon_fs_entity_object, std);
	raidkon_fs_entity_handlers.free_obj = raidkon_fs_entity_free_obj;

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_FS_NS, "Entity", raidkon_fs_entity_methods);
	raidkon_fs_entity_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	raidkon_fs_entity_ce->create_object = raidkon_fs_entity_create_obj;
	raidkon_fs_entity_ce->default_object_handlers = &raidkon_fs_entity_handlers;
	zend_class_implements(raidkon_fs_entity_ce, 1, raidkon_fs_entity_interface_ce);

	INIT_NS_CLASS_ENTRY(ce, RAIDKON_FS_NS, "EntityInfo", raidkon_fs_entity_info_methods);
	raidkon_fs_entity_info_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
	zend_class_implements(raidkon_fs_entity_info_ce, 1, raidkon_fs_entity_info_interface_ce);

	raidkon_fs_finder_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\Finder", raidkon_fs_finder_methods);
	zend_class_implements(raidkon_fs_finder_ce, 1, raidkon_fs_finder_interface_ce);
}

void raidkon_unified_spl_fs_entity_mshutdown(void)
{
}
