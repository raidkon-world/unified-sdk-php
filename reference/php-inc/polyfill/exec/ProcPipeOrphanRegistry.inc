<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\polyfill\exec\interfaces\OrphanReleaseHookInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

use function raidkon\unified\polyfill\exec\releaseProcessHandler;

/**
 * Удерживает handler после {@see proc_close()} пока живы pipe stream resources.
 */
final class ProcPipeOrphanRegistry
{
	/** @var array<int, array{process: ExecuteProcessInterface, open: array<int, StreamInterface>}> */
	private static array $entries = [];

	/** @param array<int, StreamInterface> $pipeStreams */
	public static function retain(ExecuteProcessInterface $process, array $pipeStreams): void
	{
		$open = [];
		foreach ($pipeStreams as $stream) {
			if ($stream->isClosed()) {
				continue;
			}
			$open[\spl_object_id($stream)] = $stream;
		}
		if ($open === []) {
			self::finalizeOrphanedProcess($process);

			return;
		}

		self::$entries[\spl_object_id($process)] = [
			'process' => $process,
			'open' => $open,
		];
	}

	public static function notifyPipeClosed(object $stream): void
	{
		foreach (self::$entries as $pid => $entry) {
			$sid = \spl_object_id($stream);
			if (!isset($entry['open'][$sid])) {
				continue;
			}

			unset(self::$entries[$pid]['open'][$sid]);
			if (self::$entries[$pid]['open'] === []) {
				self::finalizeOrphanedProcess($entry['process']);
				unset(self::$entries[$pid]);
			}

			return;
		}
	}

	private static function finalizeOrphanedProcess(ExecuteProcessInterface $process): void
	{
		if ($process instanceof OrphanReleaseHookInterface) {
			$process->onOrphanPipesReleased();
		}

		releaseProcessHandler($process);
	}
}
