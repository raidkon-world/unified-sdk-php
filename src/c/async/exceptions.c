#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "Zend/zend_exceptions.h"
#include "async_internal.h"

zend_class_entry *raidkon_async_exception_ce;
zend_class_entry *raidkon_async_timeout_exception_ce;
zend_class_entry *raidkon_async_call_cancelled_exception_ce;

static zend_class_entry *raidkon_async_register_exception(
	const char *ns,
	const char *name,
	zend_class_entry *parent
)
{
	zend_class_entry ce;
	char fqcn[256];

	snprintf(fqcn, sizeof(fqcn), "%s\\%s", ns, name);
	INIT_CLASS_ENTRY(ce, fqcn, NULL);

	return zend_register_internal_class_ex(&ce, parent);
}

void raidkon_async_exceptions_minit(void)
{
	raidkon_async_exception_ce = raidkon_async_register_exception(
		RAIDKON_ASYNC_NS "\\exceptions", "AsyncException", zend_ce_exception);
	raidkon_async_timeout_exception_ce = raidkon_async_register_exception(
		RAIDKON_ASYNC_NS "\\exceptions", "TimeoutException", raidkon_async_exception_ce);
	raidkon_async_call_cancelled_exception_ce = raidkon_async_register_exception(
		RAIDKON_ASYNC_NS "\\exceptions", "CallCancelledException", raidkon_async_exception_ce);
}
