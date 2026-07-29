<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\exec\interfaces\ProcessHandleInterface;
use raidkon\unified\exec\interfaces\ProcessPipesInterface;
use raidkon\unified\polyfill\exec\interfaces\BaseProcessInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Дескриптор управляемого процесса (доступен при Option::$controlExecute = true).
 */
final class ExecuteProcess implements ExecuteProcessInterface, BaseProcessInterface
{
	public function __construct(
		private readonly ProcessHandleInterface $handle,
		private readonly ?ProcessPipesInterface $pipes = null,
		private readonly ?StreamInterface $primaryStream = null,
	)  {}

	public function getHandle(): ProcessHandleInterface
	 {}

	public function getPipes(): ?ProcessPipesInterface
	 {}

	public function getPrimaryStream(): ?StreamInterface
	 {}

	public function isRunning(): bool
	 {}

	public function getStatus(): ProcessStatus
	 {}

	public function kill(int $signal = 15): bool
	 {}

	public function close(): int
	 {}

	public function isClosed(): bool
	 {}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	 {}

	public function shouldReleaseHandlerWhenResourceDestroyed(): bool
	 {}
}
