#ifndef RAIDKON_UNIFIED_STREAM_OPS_H
#define RAIDKON_UNIFIED_STREAM_OPS_H

#include "php.h"
#include "main/php_streams.h"

bool raidkon_unified_stream_validate_handler(zend_object *handler, char *error, size_t error_size);

/** C ProxyStream (stream_proxy.c): inner StreamInterface handler, or NULL. */
zend_object *raidkon_unified_proxy_stream_inner_handler(zend_object *handler);

zend_object *raidkon_unified_stream_unwrap_proxy_handler(zend_object *handler);

php_stream *raidkon_unified_stream_create(zend_object *handler);

bool raidkon_unified_stream_is_io_selectable(php_stream *stream);
/** true, если stream — наш ResourceStream/ProxyStream (has abstract data). */
bool raidkon_unified_stream_has_raidkon_data(php_stream *stream);void raidkon_unified_stream_sync_poll_pipe(php_stream *stream, bool watch_write);
void raidkon_unified_stream_register_endpoint_poll(int endpoint_id, php_stream *stream);
void raidkon_unified_stream_unregister_endpoint_poll(int endpoint_id);
void raidkon_unified_stream_signal_poll_for_endpoint(int endpoint_id);
void raidkon_unified_stream_signal_poll_pipe(php_stream *stream);
void raidkon_unified_stream_signal_registered_endpoint_polls(void);

/** Blocking poll on registered endpoint poll_r (+ optional global wake fd); drains on wake. */
int raidkon_unified_stream_blocking_wait_registered_polls(int timeout_ms);
bool raidkon_unified_stream_check_select_ready(
	php_stream *stream,
	bool watch_read,
	bool watch_write,
	bool watch_except
);
int raidkon_unified_stream_select_poll_fd(php_stream *stream, bool watch_write);

/* Poll fd without invoking handler readiness (avoids isReadableForSelect recursion). */
int raidkon_unified_stream_select_poll_fd_nosync(php_stream *stream, bool watch_write);

/* poll_r wake fd for embed stream_select (native_backed + bridge notify). */
int raidkon_unified_stream_select_wake_poll_fd(php_stream *stream);

/* ResourceStream over native proc/pipe fd — bypass synthetic poll pipepair. */
zend_object *raidkon_unified_resource_stream_resolve_handler(zend_object *handler);
int raidkon_unified_resource_stream_native_select_fd(zend_object *handler);
php_stream *raidkon_unified_resource_stream_native_php_stream(zend_object *handler);
bool raidkon_unified_stream_is_native_backed_proc_pipe(php_stream *stream);

bool raidkon_unified_resource_stream_return_cached_unified(zend_object *handler, zval *return_value);

bool raidkon_unified_stream_skip_unified_cache(zend_object *handler);

void raidkon_unified_stream_prepare_embed_pipe_resource(zend_object *handler);

void raidkon_unified_resource_stream_cache_unified(zend_object *handler, zval *unified);

zend_object *raidkon_unified_stream_handler_object(php_stream *stream);

bool raidkon_unified_stream_select_depth_active(void);

void raidkon_unified_stream_forget_cached_unified(zend_object *handler, php_stream *closing_stream);

void raidkon_unified_stream_embed_pump_proc_pipes(void);

/** Embed host: stdin relay pump after native proc-pipe fwrite. */
void raidkon_unified_stream_embed_pump_stdin_relays(void);

/** Embed host: end deferred stream_select after post-select fwrite delivered stdin. */
void raidkon_unified_stream_embed_leave_select_after_stdin_write(void);

/** Embed host: stdout/stderr relay pump before native proc-pipe fread. */
void raidkon_unified_stream_embed_pump_stdout_stderr_relays(void);

/** Embed host: post-poll_r wake relay pump under RelayPump epoch (RealSelect nested). */
void raidkon_unified_stream_embed_pump_stdout_stderr_relays_post_poll_wake(void);

/** Embed host: drain stdout/stderr relays after post-select stdin fwrite. */
void raidkon_unified_stream_embed_pump_stdout_stderr_relays_until_drained(void);
void raidkon_unified_stream_embed_notify_proc_stream_user_closed(zend_object *proc_stream);
void raidkon_unified_stream_embed_deliver_deferred_on_stdout_read(void);
void raidkon_unified_resource_stream_mark_embed_proc_user_closed(zend_object *handler);
void raidkon_unified_resource_stream_mark_embed_proc_user_closed_embed_fclose(zend_object *handler);
void raidkon_unified_resource_stream_fclose_native_backing(zend_object *handler);

bool raidkon_unified_stream_is_embed_os_proc_pipe_stream(php_stream *stream);
void raidkon_unified_embed_proc_pipe_register_unified(zval *unified, zend_object *handler);
void raidkon_unified_embed_proc_pipe_set_bridge_endpoint(zend_object *handler, int endpoint_id);
void raidkon_unified_embed_proc_pipe_signal_poll_for_endpoint(int endpoint_id);
bool raidkon_unified_embed_proc_pipe_fclose_user_zval(zval *unified);
int raidkon_unified_embed_proc_count_open_registry(void);
void raidkon_unified_embed_proc_pipe_mark_relay_closed(int proc_fd);
bool raidkon_unified_embed_proc_pipe_relay_closed(int proc_fd);

/** True when handler (or ProxyStream rs) is EmbedProcPipeResource procStream. */
bool raidkon_unified_stream_handler_is_embed_os_proc_pipe_object(zend_object *handler);

/** Embed host: nested worker not started yet (deferred proc_open). */
bool raidkon_unified_stream_embed_has_deferred_proc(void);

#endif
