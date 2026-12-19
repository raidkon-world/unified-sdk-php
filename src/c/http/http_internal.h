#ifndef RAIDKON_UNIFIED_HTTP_INTERNAL_H
#define RAIDKON_UNIFIED_HTTP_INTERNAL_H

#include "php.h"
#include "http.h"

zend_string *raidkon_http_request_read_url(zend_object *request);
zend_string *raidkon_http_request_read_method(zend_object *request);
void raidkon_http_request_read_headers(zend_object *request, zval *headers);
void raidkon_http_request_read_body(zend_object *request, zval *body);
void raidkon_http_request_read_signal(zend_object *request, zval *signal);
zend_object *raidkon_http_response_create(zend_long status, zval *headers, zend_string *body);

/* ZVAL_ARR() всегда ставит IS_ARRAY_EX (refcounted). Для interned []
 * это заставляет write_property делать ADDREF по zend_empty_array. */
static inline void raidkon_http_zval_array_dup(zval *dst, HashTable *src)
{
	if (src == NULL) {
		array_init(dst);
		return;
	}

	ZVAL_ARR(dst, zend_array_dup(src));
}

/* PHP 8+: zend_read_property() возвращает указатель на значение.
 * rv заполняется только когда свойство нельзя отдать напрямую. */
static inline zval *raidkon_http_read_prop(
	zend_class_entry *scope,
	zend_object *object,
	const char *name,
	size_t name_len,
	zval *rv
)
{
	return zend_read_property(scope, object, name, name_len, 1, rv);
}

#endif
