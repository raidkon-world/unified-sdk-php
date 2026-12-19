#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "php.h"
#include "../raidkon_arginfo.h"
#include "Zend/zend_API.h"
#include "../raidkon_php_compat.h"
#include "Zend/zend_exceptions.h"
#include "Zend/zend_closures.h"
#include "ext/standard/php_string.h"
#include "../async/async_internal.h"
#include "http.h"
#include "http_internal.h"
#include "transport.h"

#include <string.h>

#ifdef HAVE_HTTP_TRANSPORT_CURL
#include <curl/curl.h>
#endif

typedef struct {
	char *data;
	size_t len;
} raidkon_http_curl_buffer;

typedef struct {
#ifdef HAVE_HTTP_TRANSPORT_CURL
	CURL *easy;
	raidkon_http_curl_buffer buffer;
	struct curl_slist *header_list;
	char *post_fields;
#endif
	zend_object *promise;
} raidkon_http_pending_request;

#ifdef HAVE_HTTP_TRANSPORT_CURL
static CURLM *raidkon_http_curl_multi = NULL;
#endif

static HashTable raidkon_http_pending;
static zend_bool raidkon_http_pending_initialized = 0;
static zval raidkon_http_poller;
static zend_bool raidkon_http_poller_registered = 0;

static void raidkon_http_transport_reject_runtime(zend_object *promise, const char *message)
{
	zval ex;

	object_init_ex(&ex, zend_ce_exception);
	zend_update_property_string(zend_ce_exception, Z_OBJ(ex), "message", sizeof("message") - 1, message);
	raidkon_promise_reject_obj(promise, &ex);
	zval_ptr_dtor(&ex);
}

static zend_bool raidkon_http_signal_is_aborted(zval *signal)
{
	zval ret;

	if (Z_TYPE_P(signal) != IS_OBJECT || !instanceof_function(Z_OBJCE_P(signal), raidkon_http_abort_signal_ce)) {
		return 0;
	}

	raidkon_zend_call_method_with_0_params(
		Z_OBJ_P(signal),
		raidkon_http_abort_signal_ce,
		NULL,
		"isAborted",
		&ret
	);
	if (Z_TYPE(ret) == IS_TRUE) {
		zval_ptr_dtor(&ret);
		return 1;
	}
	zval_ptr_dtor(&ret);
	return 0;
}

static void raidkon_http_parse_response_headers(const char *header_raw, size_t header_len, zval *headers)
{
	char *copy;
	char *line;
	char *saveptr = NULL;

	array_init(headers);
	if (header_len == 0) {
		return;
	}

	copy = estrndup(header_raw, header_len);
	line = php_strtok_r(copy, "\r\n", &saveptr);
	while (line != NULL) {
		char *colon;

		if (line[0] != '\0' && strstr(line, "HTTP/") != line) {
			colon = strchr(line, ':');
			if (colon != NULL) {
				char *value;
				zend_string *name_key;

				*colon = '\0';
				value = colon + 1;
				while (*value == ' ') {
					value++;
				}
				name_key = zend_string_tolower(zend_string_init(line, strlen(line), 0));
				{
					zval *bucket = zend_hash_find(Z_ARRVAL_P(headers), name_key);
					if (bucket == NULL) {
						zval list;
						array_init(&list);
						add_next_index_string(&list, value);
						zend_hash_update(Z_ARRVAL_P(headers), name_key, &list);
					} else {
						add_next_index_string(bucket, value);
					}
				}
				zend_string_release(name_key);
			}
		}
		line = php_strtok_r(NULL, "\r\n", &saveptr);
	}
	efree(copy);
}

#ifdef HAVE_HTTP_TRANSPORT_CURL
static size_t raidkon_http_curl_write(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	size_t chunk = size * nmemb;
	raidkon_http_curl_buffer *buffer = (raidkon_http_curl_buffer *)userdata;
	char *next;

	next = erealloc(buffer->data, buffer->len + chunk + 1);
	buffer->data = next;
	memcpy(buffer->data + buffer->len, ptr, chunk);
	buffer->len += chunk;
	buffer->data[buffer->len] = '\0';

	return chunk;
}

static void raidkon_http_pending_dtor(zval *zv)
{
	raidkon_http_pending_request *pending = Z_PTR_P(zv);

	if (pending == NULL) {
		return;
	}

	if (pending->promise != NULL) {
		OBJ_RELEASE(pending->promise);
	}
	if (pending->header_list != NULL) {
		curl_slist_free_all(pending->header_list);
	}
	if (pending->easy != NULL) {
		if (raidkon_http_curl_multi != NULL) {
			curl_multi_remove_handle(raidkon_http_curl_multi, pending->easy);
		}
		curl_easy_cleanup(pending->easy);
	}
	if (pending->buffer.data != NULL) {
		efree(pending->buffer.data);
	}
	if (pending->post_fields != NULL) {
		efree(pending->post_fields);
	}
	efree(pending);
}

static void raidkon_http_transport_unregister_poller(void)
{
	if (!raidkon_http_poller_registered) {
		return;
	}

	if (zend_hash_num_elements(&raidkon_http_pending) > 0) {
		return;
	}

	raidkon_event_loop_unregister_poller(&raidkon_http_poller);
	raidkon_http_poller_registered = 0;
}

static void raidkon_http_transport_poll_curl(void)
{
	int running = 0;
	CURLMsg *msg;
	int msgs_left;

	if (raidkon_http_curl_multi == NULL || zend_hash_num_elements(&raidkon_http_pending) == 0) {
		return;
	}

	do {
		curl_multi_perform(raidkon_http_curl_multi, &running);
	} while (0);

	while ((msg = curl_multi_info_read(raidkon_http_curl_multi, &msgs_left)) != NULL) {
		CURL *easy = msg->easy_handle;
		zend_ulong easy_key = (zend_ulong)(uintptr_t)easy;
		raidkon_http_pending_request *pending;

		pending = (raidkon_http_pending_request *)zend_hash_index_find_ptr(&raidkon_http_pending, easy_key);
		if (pending == NULL) {
			continue;
		}

		if (msg->msg != CURLMSG_DONE || msg->data.result != CURLE_OK) {
			const char *err = curl_easy_strerror(msg->data.result);
			raidkon_http_transport_reject_runtime(
				pending->promise,
				err != NULL && err[0] != '\0' ? err : "curl request failed"
			);
		} else {
			long status_code = 0;
			long header_size = 0;
			zval headers, response;
			zend_string *body;

			curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status_code);
			curl_easy_getinfo(easy, CURLINFO_HEADER_SIZE, &header_size);

			raidkon_http_parse_response_headers(pending->buffer.data, (size_t)header_size, &headers);
			body = zend_string_init(
				pending->buffer.data + header_size,
				pending->buffer.len - (size_t)header_size,
				0
			);
			ZVAL_OBJ(&response, raidkon_http_response_create((zend_long)status_code, &headers, body));
			raidkon_promise_resolve_obj(pending->promise, &response);
			zval_ptr_dtor(&response);
			zval_ptr_dtor(&headers);
			zend_string_release(body);
		}

		zend_hash_index_del(&raidkon_http_pending, easy_key);
	}

	if (running > 0) {
		curl_multi_wait(raidkon_http_curl_multi, NULL, 0, 10, NULL);
	}

	raidkon_http_transport_unregister_poller();
}

static void raidkon_http_transport_poll_fn(INTERNAL_FUNCTION_PARAMETERS)
{
	raidkon_http_transport_poll_curl();
}

static const zend_function_entry raidkon_http_transport_internal_functions[] = {
	ZEND_NAMED_FE(raidkon_http_transport_poll, raidkon_http_transport_poll_fn, arginfo_raidkon_no_params)
	ZEND_FE_END
};

static void raidkon_http_transport_register_poller(void)
{
	zend_function *fn;

	if (raidkon_http_poller_registered) {
		return;
	}

	fn = (zend_function *)zend_hash_str_find_ptr(
		EG(function_table),
		"raidkon_http_transport_poll",
		sizeof("raidkon_http_transport_poll") - 1
	);
	if (!fn) {
		return;
	}

	zend_create_closure(&raidkon_http_poller, fn, NULL, NULL, NULL);
	raidkon_event_loop_register_poller(&raidkon_http_poller);
	raidkon_http_poller_registered = 1;
}

static zend_object *raidkon_http_transport_fetch_curl(zend_object *request)
{
	zend_object *promise;
	zend_string *url;
	zend_string *method;
	zval headers_zv, body_zv, signal_zv;
	CURL *easy;
	raidkon_http_pending_request *pending;
	zend_ulong easy_key;

	promise = raidkon_promise_create_pending();
	url = raidkon_http_request_read_url(request);
	method = raidkon_http_request_read_method(request);
	raidkon_http_request_read_headers(request, &headers_zv);
	raidkon_http_request_read_body(request, &body_zv);
	raidkon_http_request_read_signal(request, &signal_zv);
	(void) signal_zv;

	if (raidkon_http_curl_multi == NULL) {
		raidkon_http_curl_multi = curl_multi_init();
	}

	easy = curl_easy_init();
	if (easy == NULL) {
		raidkon_http_transport_reject_runtime(promise, "curl_init failed");
		zend_string_release(method);
		zval_ptr_dtor(&headers_zv);
		zval_ptr_dtor(&body_zv);
		zval_ptr_dtor(&signal_zv);
		return promise;
	}

	pending = ecalloc(1, sizeof(*pending));
	pending->easy = easy;
	pending->promise = promise;
	GC_ADDREF(promise);
	pending->buffer.data = NULL;
	pending->buffer.len = 0;
	pending->header_list = NULL;
	pending->post_fields = NULL;

	curl_easy_setopt(easy, CURLOPT_URL, ZSTR_VAL(url));
	curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, raidkon_http_curl_write);
	curl_easy_setopt(easy, CURLOPT_WRITEDATA, &pending->buffer);
	curl_easy_setopt(easy, CURLOPT_HEADER, 1L);
	curl_easy_setopt(easy, CURLOPT_CUSTOMREQUEST, ZSTR_VAL(method));
	curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(easy, CURLOPT_MAXREDIRS, 5L);

	if (Z_TYPE(headers_zv) == IS_ARRAY) {
		zval *value;
		zend_string *name;

		ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL(headers_zv), name, value) {
			char line[4096];
			zend_string *value_str;

			if (name == NULL || Z_TYPE_P(value) != IS_STRING) {
				continue;
			}
			value_str = Z_STR_P(value);
			snprintf(line, sizeof(line), "%s: %s", ZSTR_VAL(name), ZSTR_VAL(value_str));
			pending->header_list = curl_slist_append(pending->header_list, line);
		} ZEND_HASH_FOREACH_END();

		if (pending->header_list != NULL) {
			curl_easy_setopt(easy, CURLOPT_HTTPHEADER, pending->header_list);
		}
	}

	if (Z_TYPE(body_zv) == IS_STRING
		&& strcmp(ZSTR_VAL(method), "GET") != 0
		&& strcmp(ZSTR_VAL(method), "HEAD") != 0) {
		/* POSTFIELDS не копирует буфер, а Request освобождается до poll. */
		pending->post_fields = estrndup(Z_STRVAL(body_zv), Z_STRLEN(body_zv));
		curl_easy_setopt(easy, CURLOPT_POSTFIELDS, pending->post_fields);
		curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE, (long)Z_STRLEN(body_zv));
	}

	easy_key = (zend_ulong)(uintptr_t)easy;
	zend_hash_index_update_ptr(&raidkon_http_pending, easy_key, pending);

	curl_multi_add_handle(raidkon_http_curl_multi, easy);
	raidkon_http_transport_register_poller();

	zend_string_release(method);
	zval_ptr_dtor(&headers_zv);
	zval_ptr_dtor(&body_zv);
	zval_ptr_dtor(&signal_zv);

	return promise;
}
#endif

zend_object *raidkon_http_transport_fetch(zend_object *request)
{
	zval signal_zv;

	raidkon_http_request_read_signal(request, &signal_zv);
	if (raidkon_http_signal_is_aborted(&signal_zv)) {
		zend_object *promise = raidkon_promise_create_pending();
		zval_ptr_dtor(&signal_zv);
		raidkon_http_transport_reject_runtime(promise, "fetch aborted");
		return promise;
	}
	zval_ptr_dtor(&signal_zv);

#ifdef HAVE_HTTP_TRANSPORT_CURL
	return raidkon_http_transport_fetch_curl(request);
#else
	{
		zend_object *promise = raidkon_promise_create_pending();
		raidkon_http_transport_reject_runtime(promise, "HTTP transport requires libcurl");
		return promise;
	}
#endif
}

void raidkon_unified_http_transport_minit(int module_type)
{
	/* Таблица живёт между запросами: persistent=1, иначе arData после fetch
	 * оказывается в памяти запроса и zend_hash_destroy на MSHUTDOWN бьёт кучу. */
	zend_hash_init(&raidkon_http_pending, 8, NULL,
#ifdef HAVE_HTTP_TRANSPORT_CURL
		raidkon_http_pending_dtor
#else
		NULL
#endif
		, 1);
	raidkon_http_pending_initialized = 1;
	ZVAL_UNDEF(&raidkon_http_poller);
	raidkon_http_poller_registered = 0;
#ifdef HAVE_HTTP_TRANSPORT_CURL
	curl_global_init(CURL_GLOBAL_DEFAULT);
	zend_register_functions(NULL, raidkon_http_transport_internal_functions, NULL, module_type);
#endif
}

void raidkon_unified_http_transport_mshutdown(void)
{
	if (raidkon_http_pending_initialized) {
		zend_hash_destroy(&raidkon_http_pending);
		raidkon_http_pending_initialized = 0;
	}
	if (Z_TYPE(raidkon_http_poller) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_http_poller);
		ZVAL_UNDEF(&raidkon_http_poller);
	}
#ifdef HAVE_HTTP_TRANSPORT_CURL
	if (raidkon_http_curl_multi != NULL) {
		curl_multi_cleanup(raidkon_http_curl_multi);
		raidkon_http_curl_multi = NULL;
	}
	curl_global_cleanup();
#endif
}

void raidkon_unified_http_transport_rshutdown(void)
{
	if (raidkon_http_poller_registered) {
		raidkon_event_loop_unregister_poller(&raidkon_http_poller);
		raidkon_http_poller_registered = 0;
	}
	if (raidkon_http_pending_initialized) {
		zend_hash_clean(&raidkon_http_pending);
	}
	/* Closure поллера нельзя освобождать на MSHUTDOWN: objects_store уже уничтожен. */
	if (Z_TYPE(raidkon_http_poller) != IS_UNDEF) {
		zval_ptr_dtor(&raidkon_http_poller);
		ZVAL_UNDEF(&raidkon_http_poller);
	}
}
