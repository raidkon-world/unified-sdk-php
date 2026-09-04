#ifndef RAIDKON_UNIFIED_STREAM_OPS_H
#define RAIDKON_UNIFIED_STREAM_OPS_H

#include "php.h"
#include "main/php_streams.h"

bool raidkon_unified_stream_validate_handler(zend_object *handler, char *error, size_t error_size);

php_stream *raidkon_unified_stream_create(zend_object *handler);

bool raidkon_unified_stream_is_io_selectable(php_stream *stream);
void raidkon_unified_stream_sync_poll_pipe(php_stream *stream, bool watch_write);
bool raidkon_unified_stream_check_select_ready(
	php_stream *stream,
	bool watch_read,
	bool watch_write,
	bool watch_except
);
int raidkon_unified_stream_select_poll_fd(php_stream *stream, bool watch_write);

/* ResourceStream over native proc/pipe fd — bypass synthetic poll pipepair. */
int raidkon_unified_resource_stream_native_select_fd(zend_object *handler);
php_stream *raidkon_unified_resource_stream_native_php_stream(zend_object *handler);
bool raidkon_unified_stream_is_native_backed_proc_pipe(php_stream *stream);

#endif
