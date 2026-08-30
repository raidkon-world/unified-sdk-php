#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_ITER_NS "raidkon\\unified\\fs\\iterators"

zend_class_entry *raidkon_fs_filtered_iterator_ce;
zend_class_entry *raidkon_fs_list_iterator_ce;
zend_class_entry *raidkon_fs_entities_iterator_ce;

typedef struct {
	zval children;
	zend_long index;
	zend_object std;
} raidkon_fs_list_iterator_object;

static zend_object_handlers raidkon_fs_list_iterator_handlers;

static inline raidkon_fs_list_iterator_object *raidkon_fs_list_iterator_from_obj(zend_object *obj)
{
	return (raidkon_fs_list_iterator_object *) ((char *) obj - XtOffsetOf(raidkon_fs_list_iterator_object, std));
}

static void raidkon_fs_list_iterator_free_obj(zend_object *obj)
{
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(obj);

	zval_ptr_dtor(&it->children);
	zend_object_std_dtor(obj);
}

static zend_object *raidkon_fs_list_iterator_create_obj(zend_class_entry *ce)
{
	raidkon_fs_list_iterator_object *it;

	it = ecalloc(1, sizeof(*it));
	zend_object_std_init(&it->std, ce);
	object_properties_init(&it->std, ce);
	ZVAL_UNDEF(&it->children);
	it->index = 0;
	it->std.handlers = &raidkon_fs_list_iterator_handlers;

	return &it->std;
}

static zend_class_entry *raidkon_fs_lookup_iterator_class(const char *name, size_t name_len)
{
	zend_string *class_name;
	zend_class_entry *ce;

	class_name = zend_string_init(name, name_len, 0);
	ce = zend_lookup_class(class_name);
	zend_string_release(class_name);

	return ce;
}

zend_class_entry *raidkon_fs_entities_iterator_ce_resolve(void)
{
	if (raidkon_fs_entities_iterator_ce) {
		return raidkon_fs_entities_iterator_ce;
	}

	raidkon_fs_entities_iterator_ce = raidkon_fs_lookup_iterator_class(
		"raidkon\\unified\\fs\\iterators\\EntitiesIterator",
		sizeof("raidkon\\unified\\fs\\iterators\\EntitiesIterator") - 1
	);

	return raidkon_fs_entities_iterator_ce;
}

zend_class_entry *raidkon_fs_filtered_iterator_ce_resolve(void)
{
	if (raidkon_fs_filtered_iterator_ce) {
		return raidkon_fs_filtered_iterator_ce;
	}

	raidkon_fs_filtered_iterator_ce = raidkon_fs_lookup_iterator_class(
		"raidkon\\unified\\fs\\iterators\\FilteredIterator",
		sizeof("raidkon\\unified\\fs\\iterators\\FilteredIterator") - 1
	);

	return raidkon_fs_filtered_iterator_ce;
}

PHP_METHOD(ListIterator, __construct)
{
	zval *children = NULL;
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(ZEND_THIS));

	ZEND_PARSE_PARAMETERS_START(0, 1)
		Z_PARAM_OPTIONAL
		Z_PARAM_ARRAY(children)
	ZEND_PARSE_PARAMETERS_END();

	zval_ptr_dtor(&it->children);
	it->index = 0;
	if (children != NULL) {
		ZVAL_COPY(&it->children, children);
	} else {
		array_init(&it->children);
	}
}

PHP_METHOD(ListIterator, current)
{
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(ZEND_THIS));
	zval *child_zv;
	zend_function *of_fn;
	zval path_zv, path_obj, entity;

	if (Z_TYPE(it->children) != IS_ARRAY) {
		RETURN_NULL();
	}
	child_zv = zend_hash_index_find(Z_ARRVAL(it->children), (zend_ulong) it->index);
	if (!child_zv || Z_TYPE_P(child_zv) != IS_STRING) {
		RETURN_NULL();
	}
	ZVAL_STR_COPY(&path_zv, Z_STR_P(child_zv));
	of_fn = zend_hash_str_find_ptr(&raidkon_fs_path_ce->function_table, "of", sizeof("of") - 1);
	if (!of_fn) {
		zval_ptr_dtor(&path_zv);
		RETURN_NULL();
	}
	zend_call_known_function(of_fn, NULL, raidkon_fs_path_ce, &path_obj, 1, &path_zv, NULL);
	zval_ptr_dtor(&path_zv);
	if (Z_TYPE(path_obj) != IS_OBJECT) {
		if (Z_TYPE(path_obj) != IS_UNDEF) {
			zval_ptr_dtor(&path_obj);
		}
		RETURN_NULL();
	}
	zend_call_method_with_0_params(
		Z_OBJ(path_obj), Z_OBJCE(path_obj), NULL, "entity", &entity
	);
	if (EG(exception)) {
		if (Z_TYPE(entity) != IS_UNDEF) {
			zval_ptr_dtor(&entity);
		}
		zval_ptr_dtor(&path_obj);
		RETURN_THROWS();
	}
	if (Z_TYPE(entity) == IS_UNDEF) {
		zval_ptr_dtor(&path_obj);
		RETURN_NULL();
	}

	zval_ptr_dtor(&path_obj);
	RETVAL_OBJ_COPY(Z_OBJ(entity));
	zval_ptr_dtor(&entity);
}

PHP_METHOD(ListIterator, key)
{
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(ZEND_THIS));

	RETURN_LONG(it->index);
}

PHP_METHOD(ListIterator, next)
{
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(ZEND_THIS));

	it->index++;
}

PHP_METHOD(ListIterator, valid)
{
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(ZEND_THIS));

	if (Z_TYPE(it->children) != IS_ARRAY) {
		RETURN_FALSE;
	}
	RETURN_BOOL(zend_hash_index_exists(Z_ARRVAL(it->children), (zend_ulong) it->index));
}

PHP_METHOD(ListIterator, rewind)
{
	raidkon_fs_list_iterator_object *it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(ZEND_THIS));

	it->index = 0;
}

static const zend_function_entry raidkon_fs_list_iterator_methods[] = {
	PHP_ME(ListIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(ListIterator, current, arginfo_raidkon_spl_fs_iterator_current, ZEND_ACC_PUBLIC)
	PHP_ME(ListIterator, key, arginfo_raidkon_spl_fs_iterator_key, ZEND_ACC_PUBLIC)
	PHP_ME(ListIterator, next, arginfo_raidkon_spl_fs_iterator_next, ZEND_ACC_PUBLIC)
	PHP_ME(ListIterator, valid, arginfo_raidkon_spl_fs_iterator_valid, ZEND_ACC_PUBLIC)
	PHP_ME(ListIterator, rewind, arginfo_raidkon_spl_fs_iterator_rewind, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

zend_class_entry *raidkon_fs_list_iterator_lookup_ce(void)
{
	zend_string *name;
	zend_class_entry *ce;

	if (raidkon_fs_list_iterator_ce) {
		return raidkon_fs_list_iterator_ce;
	}
	name = zend_string_init(
		"raidkon\\unified\\fs\\iterators\\ListIterator",
		sizeof("raidkon\\unified\\fs\\iterators\\ListIterator") - 1,
		0
	);
	ce = zend_lookup_class(name);
	zend_string_release(name);

	return ce;
}

bool raidkon_fs_list_iterator_append_entry_basenames(zval *list_iter, zval *tail)
{
	raidkon_fs_list_iterator_object *it;
	zval *path_zv;
	zend_ulong idx;
	zend_string *key;

	if (Z_TYPE_P(list_iter) != IS_OBJECT || !raidkon_fs_list_iterator_ce
		|| !instanceof_function(Z_OBJCE_P(list_iter), raidkon_fs_list_iterator_ce)) {
		return 0;
	}

	it = raidkon_fs_list_iterator_from_obj(Z_OBJ_P(list_iter));
	if (Z_TYPE(it->children) != IS_ARRAY) {
		return 0;
	}

	ZEND_HASH_FOREACH_KEY_VAL(Z_ARRVAL(it->children), idx, key, path_zv) {
		zend_string *base;

		if (Z_TYPE_P(path_zv) != IS_STRING) {
			continue;
		}
		{
			const char *val = Z_STRVAL_P(path_zv);
			size_t len = Z_STRLEN_P(path_zv);
			const char *start = val;
			const char *slash = NULL;

			while (len > 0 && val[len - 1] == '/') {
				len--;
			}
			for (size_t i = 0; i < len; i++) {
				if (val[i] == '/') {
					slash = val + i;
				}
			}
			if (slash) {
				start = slash + 1;
			}
			base = zend_string_init(start, len - (size_t) (start - val), 0);
		}
		if (ZSTR_LEN(base) > 0) {
			add_next_index_str(tail, base);
		} else {
			zend_string_release(base);
		}
	} ZEND_HASH_FOREACH_END();

	return 1;
}

void raidkon_unified_spl_fs_iterators_minit(void)
{
	zend_class_entry *iterator_ce = zend_ce_iterator;

	raidkon_fs_list_iterator_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\iterators\\ListIterator", raidkon_fs_list_iterator_methods);
	memcpy(&raidkon_fs_list_iterator_handlers, &std_object_handlers, sizeof(zend_object_handlers));
	raidkon_fs_list_iterator_handlers.offset = XtOffsetOf(raidkon_fs_list_iterator_object, std);
	raidkon_fs_list_iterator_handlers.free_obj = raidkon_fs_list_iterator_free_obj;
	raidkon_fs_list_iterator_ce->create_object = raidkon_fs_list_iterator_create_obj;
	zend_class_implements(raidkon_fs_list_iterator_ce, 1, raidkon_fs_path_iterator_interface_ce);
	if (iterator_ce) {
		zend_class_implements(raidkon_fs_list_iterator_ce, 1, iterator_ce);
	}
}

void raidkon_unified_spl_fs_iterators_mshutdown(void)
{
}
