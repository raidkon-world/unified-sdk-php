<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\exec\interfaces\ExecuteResponseInterface;

/**
 * Унифицированный результат запуска.
 */
class ExecuteResponse implements ExecuteResponseInterface
{
	public function __construct(
		public readonly int $exitCode = 0,
		public readonly string $stdout = '',
		public readonly string $stderr = '',
		public readonly ?ExecuteProcessInterface $process = null,
		public readonly ExecuteMode $mode = ExecuteMode::Shell,
	) {
	}

	public function getExitCode(): int
	{
		return $this->exitCode;
	}

	public function getStdout(): string
	{
		return $this->stdout;
	}

	public function getStderr(): string
	{
		return $this->stderr;
	}

	public function getProcess(): ?ExecuteProcessInterface
	{
		return $this->process;
	}

	public function getMode(): ExecuteMode
	{
		return $this->mode;
	}

	public function isSuccess(): bool
	{
		return $this->exitCode === 0;
	}

	public function hasProcessControl(): bool
	{
		return $this->process !== null;
	}
}
