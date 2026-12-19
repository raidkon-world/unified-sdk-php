#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "async_internal.h"

typedef struct {
	zend_object *deferred;
	zval resolve;
	zval reject;
	zend_bool settled;
} raidkon_race_ctx;

static raidkon_race_ctx raidkon_race_state;
static zend_function *raidkon_race_listener_fn;

static void raidkon_race_on_settled(INTERNAL_FUNCTION_PARAMETERS)
{
	zval *settled_zv;
	raidkon_promise_obj *settled;
	zval args[1], ret;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(settled_zv)
	ZEND_PARSE_PARAMETERS_END();

	if (raidkon_race_state.settled) {
		return;
	}

	settled = raidkon_promise_from_obj(Z_OBJ_P(settled_zv));
	raidkon_race_state.settled = 1;

	if (settled->fulfilled) {
		ZVAL_COPY(&args[0], &settled->value);
		raidkon_async_call_user(&raidkon_race_state.resolve, &ret, 1, args);
	} else {
		ZVAL_COPY(&args[0], &settled->reason);
		raidkon_async_call_user(&raidkon_race_state.reject, &ret, 1, args);
	}
	zval_ptr_dtor(&args[0]);
	zval_ptr_dtor(&ret);
	zval_ptr_dtor(&raidkon_race_state.resolve);
	zval_ptr_dtor(&raidkon_race_state.reject);
	ZVAL_UNDEF(&raidkon_race_state.resolve);
	ZVAL_UNDEF(&raidkon_race_state.reject);
}

ZEND_BEGIN_ARG_INFO_EX(arginfo_raidkon_promise_listener, 0, 0, 1)
	ZEND_ARG_INFO(0, promise)
ZEND_END_ARG_INFO()

static const zend_function_entry raidkon_race_listener_def[] = {
	ZEND_NAMED_FE(raidkon_race_on_settled, raidkon_race_on_settled, arginfo_raidkon_promise_listener)
	ZEND_FE_END
};

typedef enum {
	RAIDKON_COMBINATOR_ALL = 1,
	RAIDKON_COMBINATOR_ALL_SETTLED = 2,
	RAIDKON_COMBINATOR_ANY = 3,
} raidkon_combinator_kind;

typedef struct {
	raidkon_combinator_kind kind;
	zend_object *result;
	zval results;
	zval errors;
	uint32_t remaining;
	uint32_t live_waiters;
	zend_bool done;
	zend_bool setup_complete;
} raidkon_combinator_ctx;

typedef struct _raidkon_combinator_waiter {
	raidkon_combinator_ctx *ctx;
	zend_ulong idx;
	zend_ulong handle;
	zend_string *key;
	struct _raidkon_combinator_waiter *next;
} raidkon_combinator_waiter;

static HashTable raidkon_combinator_waiters;
static zend_bool raidkon_combinator_waiters_ready = 0;
static zend_function *raidkon_combinator_listener_fn;

static void raidkon_combinator_waiters_init(void)
{
	if (!raidkon_combinator_waiters_ready) {
		zend_hash_init(&raidkon_combinator_waiters, 8, NULL, NULL, 1);
		raidkon_combinator_waiters_ready = 1;
	}
}

static raidkon_promise_obj *raidkon_combinator_as_promise(zval *zv)
{
	if (Z_TYPE_P(zv) != IS_OBJECT) {
		return NULL;
	}
	if (!instanceof_function(Z_OBJCE_P(zv), raidkon_polyfill_promise_ce)
		&& !instanceof_function(Z_OBJCE_P(zv), raidkon_async_promise_interface_ce)) {
		return NULL;
	}
	raidkon_promise_ensure_settled(Z_OBJ_P(zv));
	return raidkon_promise_from_obj(Z_OBJ_P(zv));
}

static void raidkon_combinator_store_result(raidkon_combinator_ctx *ctx, zend_ulong idx, zend_string *key, zval *value)
{
	zval copy;

	/* zend_hash_*_update забирает zval без addref — без копии allSettled освобождал PromiseSettledResult сразу после вставки. */
	ZVAL_COPY(&copy, value);
	if (key) {
		zend_hash_update(Z_ARRVAL(ctx->results), key, &copy);
	} else {
		zend_hash_index_update(Z_ARRVAL(ctx->results), idx, &copy);
	}
}

static zval raidkon_combinator_settled_result(raidkon_promise_obj *promise, zval *plain_value)
{
	zval item;
	zval status;
	zval null;

	object_init_ex(&item, raidkon_async_promise_settled_result_ce);
	ZVAL_NULL(&null);

	if (promise) {
		if (promise->fulfilled) {
			ZVAL_STRING(&status, "fulfilled");
			zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "status", sizeof("status") - 1, &status);
			zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "value", sizeof("value") - 1, &promise->value);
			zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "reason", sizeof("reason") - 1, &null);
		} else {
			ZVAL_STRING(&status, "rejected");
			zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "status", sizeof("status") - 1, &status);
			zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "value", sizeof("value") - 1, &null);
			if (Z_TYPE(promise->reason) != IS_UNDEF) {
				zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "reason", sizeof("reason") - 1, &promise->reason);
			} else {
				zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "reason", sizeof("reason") - 1, &null);
			}
		}
	} else {
		ZVAL_STRING(&status, "fulfilled");
		zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "status", sizeof("status") - 1, &status);
		zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "value", sizeof("value") - 1, plain_value);
		zend_update_property(raidkon_async_promise_settled_result_ce, Z_OBJ(item), "reason", sizeof("reason") - 1, &null);
	}
	zval_ptr_dtor(&status);

	return item;
}

static void raidkon_combinator_finish_all(raidkon_combinator_ctx *ctx)
{
	if (ctx->done) {
		return;
	}
	ctx->done = 1;
	raidkon_promise_resolve_obj(ctx->result, &ctx->results);
}

static void raidkon_combinator_fail(raidkon_combinator_ctx *ctx, zval *reason)
{
	if (ctx->done) {
		return;
	}
	ctx->done = 1;
	raidkon_promise_reject_obj(ctx->result, reason);
}

static void raidkon_combinator_on_input(raidkon_combinator_waiter *waiter, raidkon_promise_obj *promise, zval *plain)
{
	raidkon_combinator_ctx *ctx = waiter->ctx;
	zval settled;

	if (ctx->done) {
		return;
	}

	if (ctx->kind == RAIDKON_COMBINATOR_ALL) {
		if (promise && !promise->fulfilled) {
			raidkon_combinator_fail(ctx, &promise->reason);
			return;
		}
		if (promise) {
			raidkon_combinator_store_result(ctx, waiter->idx, waiter->key, &promise->value);
		} else {
			raidkon_combinator_store_result(ctx, waiter->idx, waiter->key, plain);
		}
		if (--ctx->remaining == 0) {
			raidkon_combinator_finish_all(ctx);
		}
		return;
	}

	if (ctx->kind == RAIDKON_COMBINATOR_ALL_SETTLED) {
		settled = raidkon_combinator_settled_result(promise, plain);
		raidkon_combinator_store_result(ctx, waiter->idx, waiter->key, &settled);
		zval_ptr_dtor(&settled);
		if (--ctx->remaining == 0) {
			raidkon_combinator_finish_all(ctx);
		}
		return;
	}

	/* ANY */
	if (!promise || promise->fulfilled) {
		if (promise) {
			raidkon_promise_resolve_obj(ctx->result, &promise->value);
		} else {
			raidkon_promise_resolve_obj(ctx->result, plain);
		}
		ctx->done = 1;
		return;
	}
	raidkon_combinator_store_result(ctx, waiter->idx, waiter->key, &promise->reason);
	if (--ctx->remaining == 0) {
		zval ex;
		object_init_ex(&ex, zend_ce_exception);
		zend_update_property_string(zend_ce_exception, Z_OBJ(ex), "message", sizeof("message") - 1, "All promises were rejected");
		raidkon_combinator_fail(ctx, &ex);
		zval_ptr_dtor(&ex);
	}
}

static void raidkon_combinator_free_waiter(raidkon_combinator_waiter *waiter)
{
	if (waiter->key) {
		zend_string_release(waiter->key);
	}
	efree(waiter);
}

static void raidkon_combinator_free_ctx(raidkon_combinator_ctx *ctx)
{
	zval_ptr_dtor(&ctx->results);
	zval_ptr_dtor(&ctx->errors);
	efree(ctx);
}

static void raidkon_combinator_release_waiter(raidkon_combinator_waiter *waiter)
{
	raidkon_combinator_ctx *ctx = waiter->ctx;

	raidkon_combinator_free_waiter(waiter);
	if (ctx->live_waiters > 0) {
		ctx->live_waiters--;
	}
	if (ctx->setup_complete && ctx->live_waiters == 0) {
		raidkon_combinator_free_ctx(ctx);
	}
}

static void raidkon_combinator_register_waiter(raidkon_combinator_waiter *waiter)
{
	raidkon_combinator_waiter *head = zend_hash_index_find_ptr(&raidkon_combinator_waiters, waiter->handle);

	waiter->next = head;
	zend_hash_index_update_ptr(&raidkon_combinator_waiters, waiter->handle, waiter);
	waiter->ctx->live_waiters++;
}

static raidkon_combinator_waiter *raidkon_combinator_pop_waiter(zend_ulong handle)
{
	raidkon_combinator_waiter *head = zend_hash_index_find_ptr(&raidkon_combinator_waiters, handle);

	if (!head) {
		return NULL;
	}
	if (head->next) {
		zend_hash_index_update_ptr(&raidkon_combinator_waiters, handle, head->next);
	} else {
		zend_hash_index_del(&raidkon_combinator_waiters, handle);
	}
	head->next = NULL;
	return head;
}

static void raidkon_combinator_on_settled(INTERNAL_FUNCTION_PARAMETERS)
{
	zval *settled_zv;
	raidkon_combinator_waiter *waiter;
	raidkon_promise_obj *promise;

	ZEND_PARSE_PARAMETERS_START(1, 1)
		Z_PARAM_OBJECT(settled_zv)
	ZEND_PARSE_PARAMETERS_END();

	waiter = raidkon_combinator_pop_waiter(Z_OBJ_P(settled_zv)->handle);
	if (!waiter) {
		return;
	}
	promise = raidkon_combinator_as_promise(settled_zv);
	raidkon_combinator_on_input(waiter, promise, settled_zv);
	raidkon_combinator_release_waiter(waiter);
}

static const zend_function_entry raidkon_combinator_listener_def[] = {
	ZEND_NAMED_FE(raidkon_combinator_on_settled, raidkon_combinator_on_settled, arginfo_raidkon_promise_listener)
	ZEND_FE_END
};

static zend_function *raidkon_combinator_get_listener(void)
{
	if (!raidkon_combinator_listener_fn) {
		zend_register_functions(NULL, raidkon_combinator_listener_def, NULL, MODULE_PERSISTENT);
		raidkon_combinator_listener_fn = (zend_function *)zend_hash_str_find_ptr(
			EG(function_table),
			"raidkon_combinator_on_settled",
			sizeof("raidkon_combinator_on_settled") - 1
		);
	}
	return raidkon_combinator_listener_fn;
}

void raidkon_async_combinators_minit(int module_type)
{
	(void) module_type;
	raidkon_combinator_waiters_init();
}

static zend_function *raidkon_race_get_listener(void)
{
	if (!raidkon_race_listener_fn) {
		zend_register_functions(NULL, raidkon_race_listener_def, NULL, MODULE_PERSISTENT);
		raidkon_race_listener_fn = (zend_function *)zend_hash_str_find_ptr(
			EG(function_table),
			"raidkon_race_on_settled",
			sizeof("raidkon_race_on_settled") - 1
		);
	}

	return raidkon_race_listener_fn;
}

zend_object *raidkon_promise_static_race(HashTable *promises)
{
	zend_object *deferred;
	zval *promise_zv;
	zval listener, ret;

	if (zend_hash_num_elements(promises) == 0) {
		zend_throw_exception(zend_ce_exception, "race() requires at least one promise", 0);
		return NULL;
	}

	deferred = raidkon_promise_create_pending();
	memset(&raidkon_race_state, 0, sizeof(raidkon_race_state));
	raidkon_race_state.deferred = deferred;
	raidkon_async_array_callable(&raidkon_race_state.resolve, deferred, "resolve");
	raidkon_async_array_callable(&raidkon_race_state.reject, deferred, "reject");

	zend_create_closure(&listener, raidkon_race_get_listener(), NULL, NULL, NULL);

	ZEND_HASH_FOREACH_VAL(promises, promise_zv) {
		raidkon_promise_obj *p;

		if (Z_TYPE_P(promise_zv) != IS_OBJECT) {
			continue;
		}
		p = raidkon_promise_from_obj(Z_OBJ_P(promise_zv));
		if (!p->pending) {
			if (!raidkon_race_state.settled) {
				raidkon_race_state.settled = 1;
				if (p->fulfilled) {
					zval args[1];
					ZVAL_COPY(&args[0], &p->value);
					raidkon_async_call_user(&raidkon_race_state.resolve, &ret, 1, args);
					zval_ptr_dtor(&args[0]);
				} else {
					zval args[1];
					ZVAL_COPY(&args[0], &p->reason);
					raidkon_async_call_user(&raidkon_race_state.reject, &ret, 1, args);
					zval_ptr_dtor(&args[0]);
				}
				zval_ptr_dtor(&ret);
			}
			break;
		}
		raidkon_promise_observe(Z_OBJ_P(promise_zv), &listener);
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(&listener);
	if (raidkon_race_state.settled) {
		zval_ptr_dtor(&raidkon_race_state.resolve);
		zval_ptr_dtor(&raidkon_race_state.reject);
		ZVAL_UNDEF(&raidkon_race_state.resolve);
		ZVAL_UNDEF(&raidkon_race_state.reject);
	}

	return deferred;
}

static zend_object *raidkon_promise_static_combinator(HashTable *promises, raidkon_combinator_kind kind)
{
	zend_object *deferred;
	raidkon_combinator_ctx *ctx;
	zval *promise_zv;
	zend_ulong idx;
	zend_string *key;
	zval listener;
	uint32_t count = zend_hash_num_elements(promises);

	deferred = raidkon_promise_create_pending();
	ctx = ecalloc(1, sizeof(raidkon_combinator_ctx));
	ctx->kind = kind;
	ctx->result = deferred;
	ctx->remaining = count;
	array_init(&ctx->results);
	array_init(&ctx->errors);

	if (count == 0) {
		if (kind == RAIDKON_COMBINATOR_ANY) {
			zval ex;
			object_init_ex(&ex, zend_ce_exception);
			zend_update_property_string(zend_ce_exception, Z_OBJ(ex), "message", sizeof("message") - 1, "any() requires at least one promise");
			raidkon_promise_reject_obj(deferred, &ex);
			zval_ptr_dtor(&ex);
		} else {
			raidkon_promise_resolve_obj(deferred, &ctx->results);
		}
		raidkon_combinator_free_ctx(ctx);
		return deferred;
	}

	raidkon_combinator_waiters_init();
	zend_create_closure(&listener, raidkon_combinator_get_listener(), NULL, NULL, NULL);

	ZEND_HASH_FOREACH_KEY_VAL(promises, idx, key, promise_zv) {
		raidkon_combinator_waiter *waiter = ecalloc(1, sizeof(raidkon_combinator_waiter));
		raidkon_promise_obj *promise;

		waiter->ctx = ctx;
		waiter->idx = idx;
		waiter->key = key ? zend_string_copy(key) : NULL;

		promise = raidkon_combinator_as_promise(promise_zv);
		if (!promise || !promise->pending) {
			raidkon_combinator_on_input(waiter, promise, promise_zv);
			raidkon_combinator_free_waiter(waiter);
			if (ctx->done) {
				break;
			}
			continue;
		}

		waiter->handle = Z_OBJ_P(promise_zv)->handle;
		raidkon_combinator_register_waiter(waiter);
		raidkon_promise_observe(Z_OBJ_P(promise_zv), &listener);
	} ZEND_HASH_FOREACH_END();

	zval_ptr_dtor(&listener);
	ctx->setup_complete = 1;
	if (ctx->live_waiters == 0) {
		raidkon_combinator_free_ctx(ctx);
	}
	return deferred;
}

zend_object *raidkon_promise_static_all(HashTable *promises)
{
	return raidkon_promise_static_combinator(promises, RAIDKON_COMBINATOR_ALL);
}

zend_object *raidkon_promise_static_any(HashTable *promises)
{
	if (zend_hash_num_elements(promises) == 0) {
		zend_throw_exception(zend_ce_exception, "any() requires at least one promise", 0);
		return NULL;
	}
	return raidkon_promise_static_combinator(promises, RAIDKON_COMBINATOR_ANY);
}

zend_object *raidkon_promise_static_all_settled(HashTable *promises)
{
	return raidkon_promise_static_combinator(promises, RAIDKON_COMBINATOR_ALL_SETTLED);
}
