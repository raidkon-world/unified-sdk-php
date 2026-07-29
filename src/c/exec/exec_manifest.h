#ifndef RAIDKON_UNIFIED_EXEC_MANIFEST_H
#define RAIDKON_UNIFIED_EXEC_MANIFEST_H

/*
 * Единый список internal PHP-функций, перехватываемых exec-подсистемой.
 *
 * Макрос RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(X) разворачивается в X(name) для
 * каждой функции. Используется в exec_override.c (установка/снятие override'ов)
 * и exec_native.c (хранение и поиск оригинальных handler'ов).
 *
 * При добавлении новой перехватываемой функции достаточно дописать одну строку X(...).
 */
#define RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS(X) \
	X(exec) \
	X(system) \
	X(shell_exec) \
	X(passthru) \
	X(proc_open) \
	X(popen) \
	X(pclose) \
	X(proc_close) \
	X(proc_get_status) \
	X(proc_terminate) \
	X(proc_nice) \
	X(escapeshellarg) \
	X(escapeshellcmd)

#endif
