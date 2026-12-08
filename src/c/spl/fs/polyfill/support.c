#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "polyfill_internal.h"
#include "polyfill.h"
#include "ext/spl/spl_exceptions.h"
#include "Zend/zend_operators.h"

#include <stdarg.h>
#include <stdio.h>

/*
 * zend_hash_sort ожидает bucket_compare_func_t (Bucket *, Bucket *), тогда как
 * zend_compare принимает zval *. Передача zend_compare напрямую — несовместимый
 * тип указателя на функцию: GCC 12 (Debian) выдаёт warning, GCC 14 (Alpine)
 * считает это ошибкой и сборка падает. Та же обёртка уже используется в
 * fs/ufsr/ufsr_bindings.c.
 */
static int raidkon_polyfill_fs_bucket_compare(Bucket *a, Bucket *b)
{
	return zend_compare(&a->val, &b->val);
}

zend_class_entry *raidkon_polyfill_fs_lookup_class(const char *name)
{
	return raidkon_spl_fs_lookup_class(name);
}

zend_result raidkon_polyfill_fs_call_static(
	zend_class_entry *ce,
	const char *method,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	return raidkon_spl_fs_call_static_method(ce, method, args, num_args, return_value);
}

bool raidkon_polyfill_fs_spl_path(zend_string *path, zval *return_value)
{
	zval args[1];

	if (!raidkon_fs_path_ce) {
		return 0;
	}

	ZVAL_STR(&args[0], path);
	if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "absolute", args, 1, return_value) != SUCCESS) {
		return 0;
	}

	return !EG(exception);
}

bool raidkon_polyfill_fs_entity_is_dir(zend_string *path)
{
	zval path_obj;
	zval entity;
	zval is_dir;

	if (!raidkon_fs_path_ce || !raidkon_fs_entity_ce) {
		return 0;
	}

	{
		zval path_arg;
		ZVAL_STR(&path_arg, path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			return 0;
		}
		zval_ptr_dtor(&path_arg);
	}
	if (EG(exception)) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "entity", &entity);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ(entity), Z_OBJCE(entity), NULL, "isDir", &is_dir);
	zval_ptr_dtor(&entity);
	if (EG(exception)) {
		return 0;
	}

	bool result = Z_TYPE(is_dir) == IS_TRUE;
	zval_ptr_dtor(&is_dir);

	return result;
}

bool raidkon_polyfill_fs_path_info(zend_string *path, zval *return_value)
{
	zval path_obj;
	zval entity;
	zval info;

	if (!raidkon_fs_path_ce || !raidkon_fs_entity_ce) {
		return 0;
	}

	{
		zval path_arg;
		ZVAL_STR(&path_arg, path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			return 0;
		}
		zval_ptr_dtor(&path_arg);
	}
	if (EG(exception)) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "entity", &entity);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ(entity), Z_OBJCE(entity), NULL, "getInfo", &info);
	zval_ptr_dtor(&entity);
	if (EG(exception)) {
		return 0;
	}

	ZVAL_COPY_VALUE(return_value, &info);

	return 1;
}

bool raidkon_polyfill_fs_spl_dir_entries(zend_string *path, zval *return_value)
{
	zval path_obj;
	zval entities;
	zval tail;
	HashPosition pos;
	zend_string *key;
	zval *entity_zv;
	zend_ulong idx;

	if (!raidkon_fs_path_ce) {
		return 0;
	}

	{
		zval path_arg;
		ZVAL_STR(&path_arg, path);
		if (raidkon_polyfill_fs_call_static(raidkon_fs_path_ce, "of", &path_arg, 1, &path_obj) != SUCCESS) {
			zval_ptr_dtor(&path_arg);
			return 0;
		}
		zval_ptr_dtor(&path_arg);
	}
	if (EG(exception)) {
		return 0;
	}

	zend_call_method_with_0_params(Z_OBJ(path_obj), raidkon_fs_path_ce, NULL, "entities", &entities);
	zval_ptr_dtor(&path_obj);
	if (EG(exception)) {
		return 0;
	}

	array_init(&tail);
	if (Z_TYPE(entities) == IS_OBJECT) {
		zend_call_method_with_0_params(Z_OBJ(entities), Z_OBJCE(entities), NULL, "rewind", NULL);
		while (1) {
			zval valid;
			zend_call_method_with_0_params(Z_OBJ(entities), Z_OBJCE(entities), NULL, "valid", &valid);
			if (EG(exception) || Z_TYPE(valid) != IS_TRUE) {
				zval_ptr_dtor(&valid);
				break;
			}
			zval_ptr_dtor(&valid);

			zval current;
			zend_call_method_with_0_params(Z_OBJ(entities), Z_OBJCE(entities), NULL, "current", &current);
			if (EG(exception)) {
				break;
			}
			{
				zval basename;
				zend_call_method_with_0_params(Z_OBJ(current), Z_OBJCE(current), NULL, "basename", &basename);
				if (!EG(exception) && Z_TYPE(basename) == IS_STRING) {
					add_next_index_zval(&tail, &basename);
				} else {
					zval_ptr_dtor(&basename);
				}
			}
			zval_ptr_dtor(&current);
			zend_call_method_with_0_params(Z_OBJ(entities), Z_OBJCE(entities), NULL, "next", NULL);
		}
	} else if (Z_TYPE(entities) == IS_ARRAY) {
		ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(entities), idx, key, entity_zv) {
			if (Z_TYPE_P(entity_zv) == IS_STRING) {
				if (zend_string_equals_literal(Z_STR_P(entity_zv), ".")
					|| zend_string_equals_literal(Z_STR_P(entity_zv), "..")) {
					continue;
				}
				Z_ADDREF_P(entity_zv);
				add_next_index_zval(&tail, entity_zv);
				continue;
			}
			if (Z_TYPE_P(entity_zv) != IS_OBJECT) {
				continue;
			}
			{
				zval basename;
				zend_call_method_with_0_params(Z_OBJ_P(entity_zv), Z_OBJCE_P(entity_zv), NULL, "basename", &basename);
				if (!EG(exception) && Z_TYPE(basename) == IS_STRING) {
					add_next_index_zval(&tail, &basename);
				} else {
					zval_ptr_dtor(&basename);
				}
			}
		} ZEND_HASH_FOREACH_END();
	}
	zval_ptr_dtor(&entities);

	zend_hash_sort(Z_ARRVAL(tail), raidkon_polyfill_fs_bucket_compare, 0);

	array_init(return_value);
	add_index_str(return_value, 0, zend_string_init(".", 1, 0));
	add_index_str(return_value, 1, zend_string_init("..", 2, 0));
	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(tail), idx, key, entity_zv) {
		Z_ADDREF_P(entity_zv);
		add_next_index_zval(return_value, entity_zv);
	} ZEND_HASH_FOREACH_END();
	zval_ptr_dtor(&tail);

	return 1;
}

void raidkon_polyfill_fs_throw_unexpected_value(const char *fmt, ...)
{
	char message[512];
	va_list args;

	va_start(args, fmt);
	vsnprintf(message, sizeof(message), fmt, args);
	va_end(args);

	zend_throw_exception_ex(spl_ce_UnexpectedValueException, 0, "%s", message);
}

/* --- namespace functions (SplSupport.inc) --- */

static PHP_FUNCTION(raidkon_polyfill_fs_spl_absolute_path)
{
	zend_string *path;
	zval normalized;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_spl_path(path, &normalized)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&normalized);
}

static PHP_FUNCTION(raidkon_polyfill_fs_spl_path_fn)
{
	zend_string *path;
	zval normalized;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_spl_path(path, &normalized)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&normalized);
}

static PHP_FUNCTION(raidkon_polyfill_fs_spl_path_info_fn)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_path_info(path, return_value)) {
		RETURN_THROWS();
	}
}

static PHP_FUNCTION(raidkon_polyfill_fs_spl_path_type_string)
{
	zval *type_zv;
	zval type_str;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(type_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_fs_path_type_ce || !instanceof_function(Z_OBJCE_P(type_zv), raidkon_fs_path_type_ce)) {
		RETURN_FALSE;
	}

	zend_call_method_with_0_params(Z_OBJ_P(type_zv), Z_OBJCE_P(type_zv), NULL, "name", &type_str);
	if (EG(exception)) {
		RETURN_THROWS();
	}

	if (Z_TYPE(type_str) != IS_STRING) {
		zval_ptr_dtor(&type_str);
		RETURN_FALSE;
	}

	{
		zend_string *name = Z_STR(type_str);
		if (zend_string_equals_literal(name, "File")) {
			RETVAL_STRING("file");
		} else if (zend_string_equals_literal(name, "Dir")) {
			RETVAL_STRING("dir");
		} else if (zend_string_equals_literal(name, "Link")) {
			RETVAL_STRING("link");
		} else if (zend_string_equals_literal(name, "Fifo")) {
			RETVAL_STRING("fifo");
		} else if (zend_string_equals_literal(name, "Char")) {
			RETVAL_STRING("char");
		} else if (zend_string_equals_literal(name, "Block")) {
			RETVAL_STRING("block");
		} else if (zend_string_equals_literal(name, "Socket")) {
			RETVAL_STRING("socket");
		} else {
			RETVAL_STRING("unknown");
		}
	}
	zval_ptr_dtor(&type_str);
}

static PHP_FUNCTION(raidkon_polyfill_fs_spl_dir_entries_fn)
{
	zend_string *path;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(path)
	ZEND_PARSE_PARAMETERS_END();

	if (!raidkon_polyfill_fs_spl_dir_entries(path, return_value)) {
		RETURN_THROWS();
	}
}

static PHP_FUNCTION(raidkon_polyfill_fs_spl_fnmatch_path)
{
	zend_string *pattern, *filename;
	zval normalized;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_STR(pattern)
		Z_PARAM_STR(filename)
	ZEND_PARSE_PARAMETERS_END();

	if (!memchr(ZSTR_VAL(pattern), '/', ZSTR_LEN(pattern))
		&& !memchr(ZSTR_VAL(filename), '/', ZSTR_LEN(filename))) {
		zval args[1];
		zend_class_entry *alias_ce = raidkon_polyfill_fs_lookup_class("raidkon\\unified\\fs\\AliasRegistry");

		if (!alias_ce) {
			RETURN_FALSE;
		}
		ZVAL_STR(&args[0], filename);
		if (raidkon_polyfill_fs_call_static(alias_ce, "resolve", args, 1, return_value) != SUCCESS) {
			zval_ptr_dtor(&args[0]);
			RETURN_THROWS();
		}
		zval_ptr_dtor(&args[0]);
		return;
	}

	if (!raidkon_polyfill_fs_spl_path(filename, &normalized)) {
		RETURN_THROWS();
	}
	RETURN_COPY_VALUE(&normalized);
}

static const zend_function_entry raidkon_polyfill_fs_support_functions[] = {
	ZEND_NS_FENTRY(
		RAIDKON_POLYFILL_FS_NS, spl_absolute_path, zif_raidkon_polyfill_fs_spl_absolute_path,
		arginfo_raidkon_spl_fs_none, 0)
	ZEND_NS_FENTRY(
		RAIDKON_POLYFILL_FS_NS, spl_path, zif_raidkon_polyfill_fs_spl_path_fn,
		arginfo_raidkon_spl_fs_none, 0)
	ZEND_NS_FENTRY(
		RAIDKON_POLYFILL_FS_NS, spl_path_info, zif_raidkon_polyfill_fs_spl_path_info_fn,
		arginfo_raidkon_spl_fs_none, 0)
	ZEND_NS_FENTRY(
		RAIDKON_POLYFILL_FS_NS, spl_path_type_string, zif_raidkon_polyfill_fs_spl_path_type_string,
		arginfo_raidkon_spl_fs_none, 0)
	ZEND_NS_FENTRY(
		RAIDKON_POLYFILL_FS_NS, spl_dir_entries, zif_raidkon_polyfill_fs_spl_dir_entries_fn,
		arginfo_raidkon_spl_fs_none, 0)
	ZEND_NS_FENTRY(
		RAIDKON_POLYFILL_FS_NS, spl_fnmatch_path, zif_raidkon_polyfill_fs_spl_fnmatch_path,
		arginfo_raidkon_spl_fs_none, 0)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_polyfill_support_minit(void)
{
	zend_register_functions(NULL, raidkon_polyfill_fs_support_functions, NULL, MODULE_PERSISTENT);
}

void raidkon_unified_spl_fs_polyfill_support_mshutdown(void)
{
	zend_unregister_functions(raidkon_polyfill_fs_support_functions, -1, NULL);
}
