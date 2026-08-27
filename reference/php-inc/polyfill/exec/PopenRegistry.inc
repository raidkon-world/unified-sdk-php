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
	{
		if (!\is_resource($pipe)) {
			return;
		}

		self::$processes[self::key($pipe)] = $process;
	}

	public static function has(mixed $pipe): bool
	{
		return \is_resource($pipe) && isset(self::$processes[self::key($pipe)]);
	}

	public static function close(mixed $pipe): int
	{
		if (!\is_resource($pipe)) {
			return -1;
		}

		$key = self::key($pipe);
		$process = self::$processes[$key] ?? null;
		unset(self::$processes[$key]);

		if (!$process instanceof ExecuteProcessInterface) {
			return (int) Native::call('pclose', [$pipe]);
		}

		@\fclose($pipe);

		return $process->close();
	}

	private static function key(mixed $pipe): int
	{
		return \is_object($pipe) ? \spl_object_id($pipe) : (int) $pipe;
	}
}
