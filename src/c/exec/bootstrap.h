#ifndef RAIDKON_UNIFIED_EXEC_BOOTSTRAP_H
#define RAIDKON_UNIFIED_EXEC_BOOTSTRAP_H

#include "php.h"

/*
 * Компилирует и подключает все inc-модули exec-подсистемы.
 *
 * prefix     — базовый путь к src/inc/ (с завершающим слэшем).
 * boot_index — сквозной счётчик compile_file для кэша bootstrap.
 * inc_path   — буфер для сборки полного пути к текущему модулю.
 *
 * Возвращает 1 при успехе, 0 если хотя бы один модуль не скомпилировался.
 */
bool raidkon_unified_exec_bootstrap_spl(
	const char *prefix,
	int *boot_index,
	char *inc_path,
	size_t inc_path_size
);

#endif
