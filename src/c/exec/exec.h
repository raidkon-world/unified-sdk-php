#ifndef RAIDKON_UNIFIED_EXEC_H
#define RAIDKON_UNIFIED_EXEC_H

#include "php.h"

/* Инициализация exec-подсистемы (ini, override'ы, PHP/C биндинги). */
void raidkon_unified_exec_minit(int module_number, int module_type);

/* Деинициализация exec-подсистемы: восстановление оригинальных handler'ов PHP. */
void raidkon_unified_exec_mshutdown(int module_number, int module_type);

void raidkon_unified_exec_rshutdown(void);

/* Загрузка exec inc-модулей после stream (ResourceStream для polyfill). */
void raidkon_unified_exec_minit_bootstrap(void);

#endif
