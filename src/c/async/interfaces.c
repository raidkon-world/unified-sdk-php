#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "async_internal.h"

zend_class_entry *raidkon_async_promise_interface_ce;
zend_class_entry *raidkon_async_call_promise_interface_ce;

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_promise_is_pending, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_promise_is_fulfilled, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_promise_is_rejected, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_promise_data, 0, 0, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_promise_error, 0, 0, IS_OBJECT, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_async_call_promise_cancel, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

static const zend_function_entry raidkon_async_promise_interface_methods[] = {
	ZEND_ABSTRACT_ME(PromiseInterface, isPending, arginfo_raidkon_async_promise_is_pending)
	ZEND_ABSTRACT_ME(PromiseInterface, isFulfilled, arginfo_raidkon_async_promise_is_fulfilled)
	ZEND_ABSTRACT_ME(PromiseInterface, isRejected, arginfo_raidkon_async_promise_is_rejected)
	ZEND_ABSTRACT_ME(PromiseInterface, data, arginfo_raidkon_async_promise_data)
	ZEND_ABSTRACT_ME(PromiseInterface, error, arginfo_raidkon_async_promise_error)
	ZEND_FE_END
};

static const zend_function_entry raidkon_async_call_promise_interface_methods[] = {
	ZEND_ABSTRACT_ME(CallPromiseInterface, cancel, arginfo_raidkon_async_call_promise_cancel)
	ZEND_FE_END
};

void raidkon_async_interfaces_minit(void)
{
	zend_class_entry ce;

	INIT_CLASS_ENTRY(ce, RAIDKON_ASYNC_NS "\\interfaces\\PromiseInterface", raidkon_async_promise_interface_methods);
	raidkon_async_promise_interface_ce = zend_register_internal_interface(&ce);

	INIT_CLASS_ENTRY(ce, RAIDKON_ASYNC_NS "\\interfaces\\CallPromiseInterface", raidkon_async_call_promise_interface_methods);
	raidkon_async_call_promise_interface_ce = zend_register_internal_interface(&ce);
	zend_class_implements(raidkon_async_call_promise_interface_ce, 1, raidkon_async_promise_interface_ce);
}
