#ifndef RAIDKON_UNIFIED_EXEC_POLYFILL_FUNC_H
#define RAIDKON_UNIFIED_EXEC_POLYFILL_FUNC_H

#include "php.h"

void raidkon_unified_exec_polyfill_func_minit(void);
void raidkon_unified_exec_polyfill_func_mshutdown(void);

void raidkon_exec_dispatch_proc_get_status_zval(zval *process, zval *return_value);
void raidkon_exec_deliver_deferred_embed_command_starts(void);
void raidkon_exec_flush_pending_stream_select_stdin(void);

#endif
