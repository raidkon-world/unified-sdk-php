<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\polyfill\exec\Native;

/**
 * Pipe resource из {@see popen()} → {@see ExecuteProcessInterface}.
 *
 * Удерживает процесс живым, пока userland не вызовет {@see pclose()}.
 */
final class PopenRegistry
{
	/** @var array<int, ExecuteProcessInterface> */
	private static array $processes = [];

	public static function register(mixed $pipe, ExecuteProcessInterface $process): void
	 {}

	public static function has(mixed $pipe): bool
	 {}

	public static function close(mixed $pipe): int
	 {}

	private static function key(mixed $pipe): int
	 {}
}
