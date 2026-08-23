#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "exceptions.h"

zend_class_entry *raidkon_unified_exceptions_exception_ce;
zend_class_entry *raidkon_unified_exceptions_runtime_exception_ce;
zend_class_entry *raidkon_unified_exceptions_fs_exception_ce;
zend_class_entry *raidkon_unified_exceptions_exec_exception_ce;

static zend_class_entry *raidkon_unified_spl_register_exception(
	const char *ns,
	const char *class_name,
	zend_class_entry *parent
)
{
	zend_class_entry ce;
	char fqcn[256];

	snprintf(fqcn, sizeof(fqcn), "%s\\%s", ns, class_name);
	INIT_CLASS_ENTRY(ce, fqcn, NULL);

	return zend_register_internal_class_ex(&ce, parent);
}

static zend_class_entry *raidkon_unified_spl_lookup_class_minit(const char *name)
{
	zend_string *lcname;
	zend_class_entry *ce;

	lcname = zend_string_tolower(zend_string_init(name, strlen(name), 0));
	ce = zend_hash_find_ptr(CG(class_table), lcname);
	zend_string_release(lcname);

	return ce;
}

void raidkon_unified_spl_exceptions_minit(void)
{
	zend_class_entry *php_runtime_exception_ce;

	php_runtime_exception_ce = raidkon_unified_spl_lookup_class_minit("RuntimeException");
	if (!php_runtime_exception_ce) {
		php_runtime_exception_ce = zend_ce_exception;
	}

	raidkon_unified_exceptions_exception_ce = raidkon_unified_spl_register_exception(
		"raidkon\\unified\\exceptions", "Exception", zend_ce_exception);
	raidkon_unified_exceptions_runtime_exception_ce = raidkon_unified_spl_register_exception(
		"raidkon\\unified\\exceptions", "RuntimeException", php_runtime_exception_ce);
	raidkon_unified_exceptions_fs_exception_ce = raidkon_unified_spl_register_exception(
		"raidkon\\unified\\exceptions\\fs", "Exception", raidkon_unified_exceptions_exception_ce);
	raidkon_unified_exceptions_exec_exception_ce = raidkon_unified_spl_register_exception(
		"raidkon\\unified\\exceptions\\exec", "Exception", raidkon_unified_exceptions_exception_ce);

#define RAIDKON_FS_EX(name) \
	raidkon_unified_spl_register_exception("raidkon\\unified\\exceptions\\fs", name, raidkon_unified_exceptions_fs_exception_ce)

	RAIDKON_FS_EX("AlreadyExistsException");
	RAIDKON_FS_EX("FileNotFoundException");
	RAIDKON_FS_EX("HandlerNotFoundException");
	RAIDKON_FS_EX("HashException");
	RAIDKON_FS_EX("NotFoundException");
	RAIDKON_FS_EX("NotReadableException");
	RAIDKON_FS_EX("NotWritableException");
	RAIDKON_FS_EX("OpenException");
	RAIDKON_FS_EX("OperationException");
	RAIDKON_FS_EX("PermissionException");
	RAIDKON_FS_EX("ReadException");
	RAIDKON_FS_EX("StatException");
	RAIDKON_FS_EX("SymlinkException");
	RAIDKON_FS_EX("TypeException");
	RAIDKON_FS_EX("WriteException");

#undef RAIDKON_FS_EX

#define RAIDKON_EXEC_EX(name) \
	raidkon_unified_spl_register_exception("raidkon\\unified\\exceptions\\exec", name, raidkon_unified_exceptions_exec_exception_ce)

	RAIDKON_EXEC_EX("CommandException");
	RAIDKON_EXEC_EX("ParseException");
	RAIDKON_EXEC_EX("PipeException");
	RAIDKON_EXEC_EX("PriorityException");
	RAIDKON_EXEC_EX("ProcessClosedException");
	RAIDKON_EXEC_EX("ProcessNotFoundException");
	RAIDKON_EXEC_EX("SignalException");
	RAIDKON_EXEC_EX("SpawnException");
	RAIDKON_EXEC_EX("TimeoutException");

#undef RAIDKON_EXEC_EX
}

void raidkon_unified_spl_exceptions_mshutdown(void)
{
}
