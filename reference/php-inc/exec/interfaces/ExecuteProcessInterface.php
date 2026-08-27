<?php
declare(strict_types=1);

namespace raidkon\unified\exec\interfaces;

use raidkon\unified\exec\interfaces\ProcessPipesInterface;
use raidkon\unified\exec\ProcessStatus;
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Управляемый дочерний процесс ({@see Option::$controlExecute}).
 */
interface ExecuteProcessInterface
{
	public function getHandle(): ProcessHandleInterface;

	public function getPipes(): ?ProcessPipesInterface;

	public function getPrimaryStream(): ?StreamInterface;

	public function isRunning(): bool;

	public function getStatus(): ProcessStatus;

	public function kill(int $signal = 15): bool;

	public function close(): int;
}
