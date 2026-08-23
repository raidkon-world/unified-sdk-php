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

#endif
