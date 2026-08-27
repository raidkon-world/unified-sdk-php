<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/**
 * Способ запуска процесса (портативный контракт, не привязан к PHP API).
 *
 * Shell  — интерпретация shell-строки (/bin/sh -c …): pipe, &&, ||, редиректы.
 * Direct — прямой spawn по argv без shell (execve-семантика): один сегмент, без метасимволов.
 */
enum ExecuteMode: int
{
	case Shell = 1;
	case Direct = 2;
}
