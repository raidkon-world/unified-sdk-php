#ifndef RAIDKON_UNIFIED_ASYNC_INTERNAL_H
#define RAIDKON_UNIFIED_ASYNC_INTERNAL_H

#include "php.h"
#include "async_fiber.h"
#include "Zend/zend_closures.h"

#define RAIDKON_ASYNC_NS "raidkon\\unified\\async"
#define RAIDKON_ASYNC_POLYFILL_NS "raidkon\\unified\\polyfill\\async"

extern zend_class_entry *raidkon_async_exception_ce;
extern zend_class_entry *raidkon_async_timeout_exception_ce;
extern zend_class_entry *raidkon_async_call_cancelled_exception_ce;
extern zend_class_entry *raidkon_async_promise_interface_ce;
extern zend_class_entry *raidkon_async_call_promise_interface_ce;
extern zend_class_entry *raidkon_async_promise_settled_result_ce;
extern zend_class_entry *raidkon_polyfill_event_loop_ce;
extern zend_class_entry *raidkon_polyfill_promise_ce;
extern zend_class_entry *raidkon_polyfill_call_promise_ce;

typedef struct {
	zend_object std;
	zend_bool pending;
	zend_bool fulfilled;
	zval value;
	zval reason;
	zval waiters;
	zval on_settle;
	zval ctor_executor;
} raidkon_promise_obj;

static inline raidkon_promise_obj *raidkon_promise_from_obj(zend_object *obj)
{
	return (raidkon_promise_obj *)((char *)obj - XtOffsetOf(raidkon_promise_obj, std));
}

void raidkon_async_exceptions_minit(void);
void raidkon_async_interfaces_minit(void);
void raidkon_async_promise_settled_result_minit(void);
void raidkon_async_event_loop_minit(void);
void raidkon_async_promise_class_minit(void);
void raidkon_async_call_promise_minit(void);
void raidkon_async_funcs_minit(int module_type);

void raidkon_async_event_loop_rinit(void);
void raidkon_async_event_loop_rshutdown(void);

void raidkon_event_loop_schedule(zend_object *fiber);
void raidkon_event_loop_pump(void);
void raidkon_event_loop_defer(zend_long ms, zval *cb);
void raidkon_event_loop_run_until(zval *condition);
void raidkon_event_loop_run_all(void);
zend_bool raidkon_event_loop_has_work(void);
zend_bool raidkon_event_loop_tick_once(void);
void raidkon_event_loop_wait_for_next_timer(void);
void raidkon_event_loop_register_poller(zval *poller);
void raidkon_event_loop_unregister_poller(zval *poller);

void raidkon_async_wire_minit(int module_type);
void raidkon_promise_fiber_entry(INTERNAL_FUNCTION_PARAMETERS);

zend_object *raidkon_promise_create_pending(void);
void raidkon_promise_init_state(raidkon_promise_obj *promise);
void raidkon_promise_resolve_obj(zend_object *obj, zval *value);
void raidkon_promise_reject_obj(zend_object *obj, zval *reason);
void raidkon_promise_ensure_settled(zend_object *obj);
void raidkon_promise_observe(zend_object *promise, zval *listener);

zend_object *raidkon_promise_static_race(HashTable *promises);
zend_object *raidkon_promise_static_all(HashTable *promises);
zend_object *raidkon_promise_static_any(HashTable *promises);
zend_object *raidkon_promise_static_all_settled(HashTable *promises);
void raidkon_async_combinators_minit(int module_type);
void raidkon_async_rshutdown_drain(void);

static inline zend_result raidkon_async_call_user(zval *callable, zval *retval, uint32_t param_count, zval *params)
{
	return call_user_function(NULL, NULL, callable, retval, param_count, params);
}

zend_result raidkon_async_array_callable(zval *callable, zend_object *obj, const char *method);

#endif
