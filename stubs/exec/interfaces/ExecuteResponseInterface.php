<?php
declare(strict_types=1);

namespace raidkon\unified\exec\interfaces;

use raidkon\unified\exec\ExecuteMode;

/**
 * Унифицированный результат запуска команды.
 */
interface ExecuteResponseInterface
{
	public function getExitCode(): int;

	public function getStdout(): string;

	public function getStderr(): string;

	public function getProcess(): ?ExecuteProcessInterface;

	public function getMode(): ExecuteMode;

	public function isSuccess(): bool;

	public function hasProcessControl(): bool;
}
