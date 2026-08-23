#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "fs.h"

#define RAIDKON_FS_ITER_NS "raidkon\\unified\\fs\\iterators"

zend_class_entry *raidkon_fs_filtered_iterator_ce;
zend_class_entry *raidkon_fs_list_iterator_ce;
zend_class_entry *raidkon_fs_entities_iterator_ce;

PHP_METHOD(EntitiesIterator, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

PHP_METHOD(EntitiesIterator, current)
{
	RETURN_NULL();
}

PHP_METHOD(EntitiesIterator, key)
{
	RETURN_LONG(0);
}

PHP_METHOD(EntitiesIterator, next)
{
}

PHP_METHOD(EntitiesIterator, valid)
{
	RETURN_FALSE;
}

PHP_METHOD(EntitiesIterator, rewind)
{
}

static const zend_function_entry raidkon_fs_entities_iterator_methods[] = {
	PHP_ME(EntitiesIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesIterator, current, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesIterator, key, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesIterator, next, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesIterator, valid, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	PHP_ME(EntitiesIterator, rewind, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(FilteredIterator, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

static const zend_function_entry raidkon_fs_filtered_iterator_methods[] = {
	PHP_ME(FilteredIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

PHP_METHOD(ListIterator, __construct)
{
	ZEND_PARSE_PARAMETERS_NONE();
}

static const zend_function_entry raidkon_fs_list_iterator_methods[] = {
	PHP_ME(ListIterator, __construct, arginfo_raidkon_spl_fs_none, ZEND_ACC_PUBLIC)
	ZEND_FE_END
};

void raidkon_unified_spl_fs_iterators_minit(void)
{
	zend_class_entry *iterator_ce = zend_ce_iterator;

	raidkon_fs_entities_iterator_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\iterators\\EntitiesIterator", raidkon_fs_entities_iterator_methods);
	zend_class_implements(raidkon_fs_entities_iterator_ce, 1, raidkon_fs_path_iterator_interface_ce);
	if (iterator_ce) {
		zend_class_implements(raidkon_fs_entities_iterator_ce, 1, iterator_ce);
	}

	raidkon_fs_filtered_iterator_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\iterators\\FilteredIterator", raidkon_fs_filtered_iterator_methods);
	zend_class_implements(raidkon_fs_filtered_iterator_ce, 1, raidkon_fs_path_iterator_interface_ce);
	if (iterator_ce) {
		zend_class_implements(raidkon_fs_filtered_iterator_ce, 1, iterator_ce);
	}

	raidkon_fs_list_iterator_ce = raidkon_spl_fs_register_final_class(
		"raidkon\\unified\\fs\\iterators\\ListIterator", raidkon_fs_list_iterator_methods);
	zend_class_implements(raidkon_fs_list_iterator_ce, 1, raidkon_fs_path_iterator_interface_ce);
	if (iterator_ce) {
		zend_class_implements(raidkon_fs_list_iterator_ce, 1, iterator_ce);
	}
}

void raidkon_unified_spl_fs_iterators_mshutdown(void)
{
}
