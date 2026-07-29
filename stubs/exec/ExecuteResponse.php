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
	)  {}

	public function getExitCode(): int
	 {}

	public function getStdout(): string
	 {}

	public function getStderr(): string
	 {}

	public function getProcess(): ?ExecuteProcessInterface
	 {}

	public function getMode(): ExecuteMode
	 {}

	public function isSuccess(): bool
	 {}

	public function hasProcessControl(): bool
	 {}
}
