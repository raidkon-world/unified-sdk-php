#ifndef RAIDKON_UNIFIED_STREAM_OPS_H
#define RAIDKON_UNIFIED_STREAM_OPS_H

#include "php.h"
#include "main/php_streams.h"

bool raidkon_unified_stream_validate_handler(zend_object *handler, char *error, size_t error_size);

php_stream *raidkon_unified_stream_create(zend_object *handler);

#endif
