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
	 {}

	public static function notifyPipeClosed(object $stream): void
	 {}

	private static function finalizeOrphanedProcess(ExecuteProcessInterface $process): void
	 {}
}
