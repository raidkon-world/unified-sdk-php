#ifndef RAIDKON_UNIFIED_STREAM_H
#define RAIDKON_UNIFIED_STREAM_H

#include "php.h"

/* Инициализация stream-подсистемы: PHP-биндинги polyfill stream. */
void raidkon_unified_stream_minit(int module_number, int module_type);

/* Re-apply internal stream_select override (embed worker / late handlers). */
void raidkon_unified_stream_rinit(void);

void raidkon_unified_stream_rshutdown(void);

/* Деинициализация stream-подсистемы (зарезервировано под будущие ресурсы). */
void raidkon_unified_stream_mshutdown(int module_number, int module_type);

/*
 * Компилирует и подключает inc-модули stream (интерфейс, ProxyStream, wrapper).
 * Вызывается из общего SPL-bootstrap при RINIT.
 */
bool raidkon_unified_stream_bootstrap_spl_interfaces(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
);

bool raidkon_unified_stream_bootstrap_spl_handlers(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
);

bool raidkon_unified_stream_bootstrap_spl(
	const char *prefix,
	int *modules_loaded,
	char *inc_path,
	size_t inc_path_size
);

#endif
