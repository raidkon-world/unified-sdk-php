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
	) {
	}

	public function getHandle(): ProcessHandleInterface
	{
		return $this->handle;
	}

	public function getPipes(): ?ProcessPipesInterface
	{
		return $this->pipes;
	}

	public function getPrimaryStream(): ?StreamInterface
	{
		if ($this->primaryStream !== null && !$this->primaryStream->eof()) {
			return $this->primaryStream;
		}

		return $this->pipes?->getPrimaryStream();
	}

	public function isRunning(): bool
	{
		return $this->getStatus()->isRunning();
	}

	public function getStatus(): ProcessStatus
	{
		if (!$this->handle->isValid()) {
			return ProcessStatus::unknown();
		}

		return ProcessStatus::fromProcArray($this->handle->procGetStatus());
	}

	public function kill(int $signal = 15): bool
	{
		if (!$this->handle->isValid()) {
			return false;
		}

		return $this->handle->procTerminate($signal);
	}

	public function close(): int
	{
		if (!$this->handle->isValid()) {
			return -1;
		}

		$this->pipes?->release();

		return $this->handle->procClose();
	}

	public function isClosed(): bool
	{
		return !$this->handle->isValid();
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return $this->handle->isValid();
	}

	public function shouldReleaseHandlerWhenResourceDestroyed(): bool
	{
		return true;
	}
}
