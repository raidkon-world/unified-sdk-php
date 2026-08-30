#ifndef RAIDKON_SPL_FS_COMMON_H
#define RAIDKON_SPL_FS_COMMON_H

#include "php.h"
#include "../../raidkon_php_compat.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_enum.h"
#include "Zend/zend_interfaces.h"

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_spl_fs_none, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_spl_fs_iterator_current, 0, 0, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_spl_fs_iterator_key, 0, 0, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_spl_fs_iterator_next, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_spl_fs_iterator_valid, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_spl_fs_iterator_rewind, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_spl_fs_to_string, 0, 0, IS_STRING, 0)
ZEND_END_ARG_INFO()

zend_class_entry *raidkon_spl_fs_lookup_class(const char *name);

zend_class_entry *raidkon_spl_fs_register_interface(const char *fqcn);

zend_class_entry *raidkon_spl_fs_register_final_class(
	const char *fqcn,
	const zend_function_entry *functions
);

void raidkon_spl_fs_throw(const char *exception_class, const char *message);

zend_result raidkon_spl_fs_call_ns_func(
	const char *fqfn,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

zend_result raidkon_spl_fs_call_static_method(
	zend_class_entry *ce,
	const char *method,
	zval *args,
	uint32_t num_args,
	zval *return_value
);

bool raidkon_spl_fs_rule_is_muted_fs(void);

#endif
