#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_enum.h"
#include "exec_enums.h"

zend_class_entry *raidkon_unified_exec_mode_ce;
zend_class_entry *raidkon_unified_exec_scheduler_priority_ce;
zend_class_entry *raidkon_unified_exec_process_state_ce;
zend_class_entry *raidkon_unified_exec_parser_run_type_ce;
zend_class_entry *raidkon_unified_exec_parser_part_type_ce;

static void raidkon_unified_exec_register_int_enum_case(
	zend_class_entry *ce,
	const char *case_name,
	zend_long value
)
{
	zval backing;

	ZVAL_LONG(&backing, value);
	zend_enum_add_case_cstr(ce, case_name, &backing);
}

void raidkon_unified_exec_enums_minit(void)
{
	zend_class_entry *ce;

	ce = zend_register_internal_enum("raidkon\\unified\\exec\\ExecuteMode", IS_LONG, NULL);
	raidkon_unified_exec_mode_ce = ce;
	raidkon_unified_exec_register_int_enum_case(ce, "Shell", 1);
	raidkon_unified_exec_register_int_enum_case(ce, "Direct", 2);

	ce = zend_register_internal_enum("raidkon\\unified\\exec\\SchedulerPriority", IS_LONG, NULL);
	raidkon_unified_exec_scheduler_priority_ce = ce;
	raidkon_unified_exec_register_int_enum_case(ce, "Lowest", -2);
	raidkon_unified_exec_register_int_enum_case(ce, "Low", -1);
	raidkon_unified_exec_register_int_enum_case(ce, "Normal", 0);
	raidkon_unified_exec_register_int_enum_case(ce, "High", 1);
	raidkon_unified_exec_register_int_enum_case(ce, "Highest", 2);

	ce = zend_register_internal_enum("raidkon\\unified\\exec\\ProcessState", IS_LONG, NULL);
	raidkon_unified_exec_process_state_ce = ce;
	raidkon_unified_exec_register_int_enum_case(ce, "Unknown", 0);
	raidkon_unified_exec_register_int_enum_case(ce, "Running", 1);
	raidkon_unified_exec_register_int_enum_case(ce, "Stopped", 2);
	raidkon_unified_exec_register_int_enum_case(ce, "Signaled", 3);
	raidkon_unified_exec_register_int_enum_case(ce, "Exited", 4);

	ce = zend_register_internal_enum("raidkon\\unified\\exec\\parser\\RunType", IS_UNDEF, NULL);
	raidkon_unified_exec_parser_run_type_ce = ce;
	zend_enum_add_case_cstr(ce, "CMD", NULL);
	zend_enum_add_case_cstr(ce, "SHEBANG", NULL);

	ce = zend_register_internal_enum("raidkon\\unified\\exec\\parser\\ExecutePartType", IS_UNDEF, NULL);
	raidkon_unified_exec_parser_part_type_ce = ce;
	zend_enum_add_case_cstr(ce, "OPERATOR", NULL);
	zend_enum_add_case_cstr(ce, "COMMAND", NULL);
	zend_enum_add_case_cstr(ce, "COMBINATE", NULL);
}

void raidkon_unified_exec_enums_mshutdown(void)
{
}
