#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "rule.h"

zend_class_entry *raidkon_unified_exceptions_rule_ce;

static HashTable raidkon_rule_muted;

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_exceptions_rule_mute, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, rule, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_exceptions_rule_unmute, 0, 1, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, rule, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_unified_exceptions_rule_is_muted, 0, 1, _IS_BOOL, 0)
	ZEND_ARG_TYPE_INFO(0, rule, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_unified_exceptions_rule_muted, 0, 0, 1)
	ZEND_ARG_OBJ_INFO(0, callback, Closure, 0)
	ZEND_ARG_TYPE_INFO(0, rule, IS_STRING, 0)
ZEND_END_ARG_INFO()

PHP_METHOD(Rule, mute)
{
	zend_string *rule;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(rule)
	ZEND_PARSE_PARAMETERS_END();

	zend_hash_add_empty_element(&raidkon_rule_muted, rule);
}

PHP_METHOD(Rule, unmute)
{
	zend_string *rule;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(rule)
	ZEND_PARSE_PARAMETERS_END();

	zend_hash_del(&raidkon_rule_muted, rule);
}

PHP_METHOD(Rule, isMuted)
{
	zend_string *rule;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_STR(rule)
	ZEND_PARSE_PARAMETERS_END();

	RETURN_BOOL(zend_hash_exists(&raidkon_rule_muted, rule));
}

PHP_METHOD(Rule, muted)
{
	zval *callback;
	zend_string *rule = NULL;
	zval ret;
	zend_string *default_rule;

	ZEND_PARSE_PARAMETERS_START(1, 2)
		Z_PARAM_OBJECT_OF_CLASS(callback, zend_ce_closure)
		Z_PARAM_OPTIONAL
		Z_PARAM_STR(rule)
	ZEND_PARSE_PARAMETERS_END();

	if (!rule) {
		default_rule = zend_string_init("fs", sizeof("fs") - 1, 0);
		rule = default_rule;
	} else {
		default_rule = NULL;
	}

	zend_hash_add_empty_element(&raidkon_rule_muted, rule);

	if (call_user_function(EG(function_table), NULL, callback, &ret, 0, NULL) != SUCCESS) {
		zend_hash_del(&raidkon_rule_muted, rule);
		if (default_rule) {
			zend_string_release(default_rule);
		}
		RETURN_THROWS();
	}

	zend_hash_del(&raidkon_rule_muted, rule);
	if (default_rule) {
		zend_string_release(default_rule);
	}

	RETVAL_ZVAL(&ret, 1, 1);
}

static const zend_function_entry raidkon_unified_exceptions_rule_methods[] = {
	PHP_ME(Rule, mute, arginfo_raidkon_unified_exceptions_rule_mute, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Rule, unmute, arginfo_raidkon_unified_exceptions_rule_unmute, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Rule, isMuted, arginfo_raidkon_unified_exceptions_rule_is_muted, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(Rule, muted, arginfo_raidkon_unified_exceptions_rule_muted, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_unified_spl_rule_minit(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, "raidkon\\unified\\exceptions\\Rule", raidkon_unified_exceptions_rule_methods);
	ce.ce_flags |= ZEND_ACC_FINAL;
	raidkon_unified_exceptions_rule_ce = zend_register_internal_class(&ce);

	zend_declare_class_constant_string(raidkon_unified_exceptions_rule_ce, "FS", sizeof("FS") - 1, "fs");
	zend_declare_class_constant_string(raidkon_unified_exceptions_rule_ce, "EXEC", sizeof("EXEC") - 1, "exec");

	zend_hash_init(&raidkon_rule_muted, 4, NULL, NULL, 1);
}

void raidkon_unified_spl_rule_mshutdown(void)
{
	zend_hash_destroy(&raidkon_rule_muted);
}
