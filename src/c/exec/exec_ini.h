#ifndef RAIDKON_UNIFIED_EXEC_INI_H
#define RAIDKON_UNIFIED_EXEC_INI_H

#include "php.h"

struct _zend_raidkon_unified_globals;

/* Инициализация полей exec в глобалах модуля (GINIT). */
void raidkon_unified_exec_php_ini_ginit(struct _zend_raidkon_unified_globals *globals);

/* Регистрация ini-записей exec при MINIT. */
void raidkon_unified_exec_php_ini(int module_number, int module_type);

/* Снятие ini-записей exec при MShutdown. */
void raidkon_unified_exec_php_ini_mshutdown(int module_number, int module_type);

/* Вывод текущих значений exec ini в phpinfo(). */
void raidkon_unified_exec_php_ini_minfo(void);

/* Включён ли exec.auto_registration_default_parser. */
bool raidkon_unified_ini_exec_auto_registration_default_parser_enabled(void);

#endif
