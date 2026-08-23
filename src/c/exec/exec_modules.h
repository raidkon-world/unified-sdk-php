#ifndef RAIDKON_UNIFIED_EXEC_MODULES_H
#define RAIDKON_UNIFIED_EXEC_MODULES_H

#include "php.h"

/*
 * Единый упорядоченный список exec/polyfill inc-модулей.
 * Порядок задаёт зависимости (интерфейсы и enum'ы — до реализаций).
 */
bool raidkon_unified_exec_load_modules(const char *prefix);

bool raidkon_unified_exec_is_loaded(void);

size_t raidkon_unified_exec_module_count(void);

#endif
