#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "common.h"
#include "../exceptions.h"

zend_class_entry *raidkon_spl_fs_lookup_class(const char *name)
{
	zend_string *zs;
	zend_class_entry *ce;

	zs = zend_string_init(name, strlen(name), 1);
	ce = zend_lookup_class_ex(zs, NULL, ZEND_FETCH_CLASS_NO_AUTOLOAD | ZEND_FETCH_CLASS_SILENT);
	zend_string_release(zs);

	return ce;
}

zend_class_entry *raidkon_spl_fs_register_interface(const char *fqcn)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, fqcn, NULL);

	return zend_register_internal_interface(&ce);
}

zend_class_entry *raidkon_spl_fs_register_final_class(
	const char *fqcn,
	const zend_function_entry *functions
)
{
	zend_class_entry ce;
	zend_class_entry *registered;

	INIT_CLASS_ENTRY(ce, fqcn, functions);
	registered = zend_register_internal_class_ex(&ce, NULL);
	registered->ce_flags |= ZEND_ACC_FINAL;

	return registered;
}

void raidkon_spl_fs_throw(const char *exception_class, const char *message)
{
	zend_class_entry *ce = raidkon_spl_fs_lookup_class(exception_class);

	if (!ce) {
		ce = zend_ce_exception;
	}
	zend_throw_exception(ce, message, 0);
}

zend_result raidkon_spl_fs_call_ns_func(
	const char *fqfn,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zval func;

	ZVAL_STRING(&func, fqfn);
	if (call_user_function(EG(function_table), NULL, &func, return_value, num_args, args) != SUCCESS) {
		zval_ptr_dtor(&func);
		return FAILURE;
	}
	zval_ptr_dtor(&func);

	return EG(exception) ? FAILURE : SUCCESS;
}

zend_result raidkon_spl_fs_call_static_method(
	zend_class_entry *ce,
	const char *method,
	zval *args,
	uint32_t num_args,
	zval *return_value
)
{
	zend_function *fn;

	if (!ce) {
		return FAILURE;
	}
	fn = zend_hash_str_find_ptr(&ce->function_table, method, strlen(method));
	if (!fn) {
		return FAILURE;
	}
	zend_call_known_function(fn, NULL, ce, return_value, num_args, args, NULL);

	return EG(exception) ? FAILURE : SUCCESS;
}

bool raidkon_spl_fs_rule_is_muted_fs(void)
{
	zend_class_entry *rule_ce;
	zval args[1];
	zval ret;
	zend_string *rule;

	rule_ce = raidkon_spl_fs_lookup_class("raidkon\\unified\\exceptions\\Rule");
	if (!rule_ce) {
		return 0;
	}

	rule = zend_string_init("fs", sizeof("fs") - 1, 0);
	ZVAL_STR(&args[0], rule);
	if (raidkon_spl_fs_call_static_method(rule_ce, "isMuted", args, 1, &ret) != SUCCESS) {
		zend_string_release(rule);
		return 0;
	}
	zend_string_release(rule);

	bool muted = Z_TYPE(ret) == IS_TRUE;
	zval_ptr_dtor(&ret);

	return muted;
}
