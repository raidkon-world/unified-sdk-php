#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "async_internal.h"

zend_class_entry *raidkon_polyfill_event_loop_ce;

static zval raidkon_event_loop_ready;
static zval raidkon_event_loop_timers;
static zval raidkon_event_loop_pollers;

static void raidkon_event_loop_fire_due_timers(void)
{
	double now = raidkon_async_now();

	while (Z_TYPE(raidkon_event_loop_timers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_timers)) > 0) {
		zval *first = zend_hash_index_find(Z_ARRVAL(raidkon_event_loop_timers), 0);
		zval *at_zv;
		zval *cb_zv;
		zval ret;

		if (!first || Z_TYPE_P(first) != IS_ARRAY) {
			break;
		}

		at_zv = zend_hash_str_find(Z_ARRVAL_P(first), "at", sizeof("at") - 1);
		if (!at_zv || Z_TYPE_P(at_zv) != IS_DOUBLE || Z_DVAL_P(at_zv) > now + 1e-9) {
			break;
		}

		zend_hash_index_del(Z_ARRVAL(raidkon_event_loop_timers), 0);
		cb_zv = zend_hash_str_find(Z_ARRVAL_P(first), "cb", sizeof("cb") - 1);
		if (cb_zv && zend_is_callable(cb_zv, 0, NULL)) {
			raidkon_async_call_user(cb_zv, &ret, 0, NULL);
			zval_ptr_dtor(&ret);
		}
	}
}

static void raidkon_event_loop_run_pollers(void)
{
	zval *poller;
	zval ret;

	if (Z_TYPE(raidkon_event_loop_pollers) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_VAL(Z_ARRVAL(raidkon_event_loop_pollers), poller) {
		if (zend_is_callable(poller, 0, NULL)) {
			raidkon_async_call_user(poller, &ret, 0, NULL);
			zval_ptr_dtor(&ret);
		}
	} ZEND_HASH_FOREACH_END();
}

zend_bool raidkon_event_loop_tick_once(void)
{
	zval *fiber_zv;
	zend_fiber *fiber;

	raidkon_event_loop_fire_due_timers();
	raidkon_event_loop_run_pollers();

	if (Z_TYPE(raidkon_event_loop_ready) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_ready)) == 0) {
		return 0;
	}

	fiber_zv = zend_hash_index_find(Z_ARRVAL(raidkon_event_loop_ready), 0);
	zend_hash_index_del(Z_ARRVAL(raidkon_event_loop_ready), 0);
	if (!fiber_zv || Z_TYPE_P(fiber_zv) != IS_OBJECT) {
		return 1;
	}

	fiber = raidkon_async_fiber_from_obj(Z_OBJ_P(fiber_zv));
	if (raidkon_async_fiber_is_terminated(fiber)) {
		return 1;
	}

	if (!raidkon_async_fiber_is_started(fiber)) {
		zend_fiber_start(fiber, NULL);
	} else {
		zend_fiber_resume(fiber, NULL, NULL);
	}

	raidkon_event_loop_fire_due_timers();

	return 1;
}

void raidkon_event_loop_wait_for_next_timer(void)
{
	zval *first;
	zval *at_zv;
	double wait_us;

	if (Z_TYPE(raidkon_event_loop_timers) != IS_ARRAY || zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_timers)) == 0) {
		return;
	}

	first = zend_hash_index_find(Z_ARRVAL(raidkon_event_loop_timers), 0);
	if (!first || Z_TYPE_P(first) != IS_ARRAY) {
		return;
	}

	at_zv = zend_hash_str_find(Z_ARRVAL_P(first), "at", sizeof("at") - 1);
	if (!at_zv || Z_TYPE_P(at_zv) != IS_DOUBLE) {
		return;
	}

	wait_us = (Z_DVAL_P(at_zv) - raidkon_async_now()) * 1000000.0;
	if (wait_us > 0) {
		usleep((useconds_t)wait_us);
	}
}

void raidkon_event_loop_schedule(zend_object *fiber)
{
	zval fiber_zv;
	ZVAL_OBJ(&fiber_zv, fiber);
	add_next_index_zval(&raidkon_event_loop_ready, &fiber_zv);
}

void raidkon_event_loop_pump(void)
{
	while (Z_TYPE(raidkon_event_loop_ready) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_ready)) > 0) {
		raidkon_event_loop_tick_once();
	}
}

void raidkon_event_loop_defer(zend_long ms, zval *cb)
{
	zval timer;
	double at = raidkon_async_now() + (ms < 0 ? 0 : (double)ms) / 1000.0;

	array_init(&timer);
	add_assoc_double(&timer, "at", at);
	Z_TRY_ADDREF_P(cb);
	add_assoc_zval(&timer, "cb", cb);
	add_next_index_zval(&raidkon_event_loop_timers, &timer);
}

zend_bool raidkon_event_loop_has_work(void)
{
	return (Z_TYPE(raidkon_event_loop_ready) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_ready)) > 0)
		|| (Z_TYPE(raidkon_event_loop_timers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_timers)) > 0)
		|| (Z_TYPE(raidkon_event_loop_pollers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_pollers)) > 0);
}

void raidkon_event_loop_run_until(zval *condition)
{
	while (1) {
		zval ret;
		zend_bool done = 0;

		if (zend_is_callable(condition, 0, NULL)) {
			raidkon_async_call_user(condition, &ret, 0, NULL);
			done = Z_TYPE(ret) == IS_TRUE;
			zval_ptr_dtor(&ret);
		}

		if (done) {
			break;
		}

		if (!raidkon_event_loop_tick_once()) {
			if (Z_TYPE(raidkon_event_loop_timers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_timers)) > 0) {
				raidkon_event_loop_wait_for_next_timer();
			} else if (Z_TYPE(raidkon_event_loop_pollers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_pollers)) > 0) {
				raidkon_event_loop_run_pollers();
				usleep(1000);
			} else {
				break;
			}
		}
	}
}

void raidkon_event_loop_run_all(void)
{
	while (raidkon_event_loop_has_work()) {
		if (!raidkon_event_loop_tick_once()) {
			if (Z_TYPE(raidkon_event_loop_timers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_timers)) > 0) {
				raidkon_event_loop_wait_for_next_timer();
			} else if (Z_TYPE(raidkon_event_loop_pollers) == IS_ARRAY && zend_hash_num_elements(Z_ARRVAL(raidkon_event_loop_pollers)) > 0) {
				raidkon_event_loop_run_pollers();
				usleep(1000);
			} else {
				break;
			}
		}
	}
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_pump, 0, 0, IS_VOID, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_schedule, 0, 1, IS_VOID, 0)
	ZEND_ARG_OBJ_INFO(0, fiber, Fiber, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_defer, 0, 2, IS_VOID, 0)
	ZEND_ARG_TYPE_INFO(0, ms, IS_LONG, 0)
	ZEND_ARG_INFO(0, cb)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_register_poller, 0, 1, IS_VOID, 0)
	ZEND_ARG_INFO(0, poller)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_unregister_poller, 0, 1, IS_VOID, 0)
	ZEND_ARG_INFO(0, poller)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_has_work, 0, 0, _IS_BOOL, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(arginfo_raidkon_event_loop_run_until, 0, 1, IS_VOID, 0)
	ZEND_ARG_INFO(0, condition)
ZEND_END_ARG_INFO()

PHP_METHOD(EventLoop, pump)
{
	ZEND_PARSE_PARAMETERS_NONE();
	raidkon_event_loop_pump();
}

PHP_METHOD(EventLoop, schedule)
{
	zval *fiber_zv;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT_OF_CLASS(fiber_zv, zend_ce_fiber)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_event_loop_schedule(Z_OBJ_P(fiber_zv));
}

PHP_METHOD(EventLoop, defer)
{
	zend_long ms;
	zval *cb;

	ZEND_PARSE_PARAMETERS_START(2, 2)
		Z_PARAM_LONG(ms)
		Z_PARAM_ZVAL(cb)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_event_loop_defer(ms, cb);
}

void raidkon_event_loop_register_poller(zval *poller)
{
	if (Z_TYPE(raidkon_event_loop_pollers) != IS_ARRAY) {
		return;
	}

	Z_TRY_ADDREF_P(poller);
	add_next_index_zval(&raidkon_event_loop_pollers, poller);
}

PHP_METHOD(EventLoop, registerPoller)
{
	zval *poller;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(poller)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_event_loop_register_poller(poller);
}

void raidkon_event_loop_unregister_poller(zval *poller)
{
	zend_ulong idx;
	zval *entry;

	if (Z_TYPE(raidkon_event_loop_pollers) != IS_ARRAY) {
		return;
	}

	ZEND_HASH_FOREACH_NUM_KEY_VAL(Z_ARRVAL(raidkon_event_loop_pollers), idx, entry) {
		/* В массив кладётся копия zval, поэтому сравнивать нужно значение, не указатель. */
		if (zend_is_identical(entry, poller)) {
			zend_hash_index_del(Z_ARRVAL(raidkon_event_loop_pollers), idx);
			break;
		}
	} ZEND_HASH_FOREACH_END();
}

PHP_METHOD(EventLoop, unregisterPoller)
{
	zval *poller;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(poller)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_event_loop_unregister_poller(poller);
}

PHP_METHOD(EventLoop, hasWork)
{
	ZEND_PARSE_PARAMETERS_NONE();
	RETURN_BOOL(raidkon_event_loop_has_work());
}

PHP_METHOD(EventLoop, runUntil)
{
	zval *condition;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_ZVAL(condition)
	ZEND_PARSE_PARAMETERS_END();

	raidkon_event_loop_run_until(condition);
}

static const zend_function_entry raidkon_event_loop_methods[] = {
	PHP_ME(EventLoop, pump, arginfo_raidkon_event_loop_pump, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(EventLoop, schedule, arginfo_raidkon_event_loop_schedule, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(EventLoop, defer, arginfo_raidkon_event_loop_defer, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(EventLoop, registerPoller, arginfo_raidkon_event_loop_register_poller, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(EventLoop, unregisterPoller, arginfo_raidkon_event_loop_unregister_poller, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(EventLoop, hasWork, arginfo_raidkon_event_loop_has_work, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	PHP_ME(EventLoop, runUntil, arginfo_raidkon_event_loop_run_until, ZEND_ACC_PUBLIC | ZEND_ACC_STATIC)
	ZEND_FE_END
};

void raidkon_async_event_loop_minit(void)
{
	zend_class_entry ce;

	ZVAL_UNDEF(&raidkon_event_loop_ready);
	ZVAL_UNDEF(&raidkon_event_loop_timers);
	ZVAL_UNDEF(&raidkon_event_loop_pollers);

	INIT_CLASS_ENTRY(ce, RAIDKON_ASYNC_POLYFILL_NS "\\EventLoop", raidkon_event_loop_methods);
	raidkon_polyfill_event_loop_ce = zend_register_internal_class_with_flags(&ce, NULL, ZEND_ACC_FINAL);
}

void raidkon_async_event_loop_rinit(void)
{
	array_init(&raidkon_event_loop_ready);
	array_init(&raidkon_event_loop_timers);
	array_init(&raidkon_event_loop_pollers);
}

void raidkon_async_event_loop_rshutdown(void)
{
	if (Z_TYPE(raidkon_event_loop_ready) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_event_loop_ready);
		ZVAL_UNDEF(&raidkon_event_loop_ready);
	}
	if (Z_TYPE(raidkon_event_loop_timers) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_event_loop_timers);
		ZVAL_UNDEF(&raidkon_event_loop_timers);
	}
	if (Z_TYPE(raidkon_event_loop_pollers) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_event_loop_pollers);
		ZVAL_UNDEF(&raidkon_event_loop_pollers);
	}
}
