#ifndef RAIDKON_UNIFIED_ASYNC_FIBER_H
#define RAIDKON_UNIFIED_ASYNC_FIBER_H

#include "php.h"
#include "Zend/zend_fibers.h"
#include <sys/time.h>

static zend_always_inline double raidkon_async_now(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);

	return (double)tv.tv_sec + (double)tv.tv_usec / 1000000.0;
}

static zend_always_inline zend_fiber *raidkon_async_fiber_from_obj(zend_object *obj)
{
	return (zend_fiber *)obj;
}

static zend_always_inline zend_fiber *raidkon_async_fiber_current(void)
{
	return EG(active_fiber);
}

static zend_always_inline zend_bool raidkon_async_fiber_is_started(zend_fiber *fiber)
{
	return fiber && fiber->context.status != ZEND_FIBER_STATUS_INIT;
}

static zend_always_inline zend_bool raidkon_async_fiber_is_terminated(zend_fiber *fiber)
{
	return !fiber || fiber->context.status == ZEND_FIBER_STATUS_DEAD;
}

#endif
