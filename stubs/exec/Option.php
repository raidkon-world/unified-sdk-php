<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/**
 * Семантические опции запуска (одинаковый контракт на всех языках / C-runtime).
 */
final class Option
{
	/**
	 * @param array<string, string>|null $env дополнение/переопределение окружения дочернего процесса
	 */
	public function __construct(
		public readonly ExecuteMode $mode = ExecuteMode::Shell,
		public readonly bool $stdoutPrint = false,
		public readonly bool $stderrPrint = false,
		public readonly bool $captureStdout = true,
		public readonly bool $captureStderr = false,
		public readonly bool $controlExecute = false,
		public readonly bool $stdinPipe = false,
		public readonly bool $wait = true,
		public readonly bool $mergeStderrToStdout = false,
		public readonly ?string $cwd = null,
		public readonly ?array $env = null,
		public readonly ?int $timeoutSeconds = null,
		/** Приоритет дочернего процесса при spawn (не host); см. {@see Execute::setHostPriority()}. */
		public readonly ?SchedulerPriority $priority = null,
	)  {}

	public static function defaults(): self
	 {}

	public function withMode(ExecuteMode $mode): self
	 {}

	public function withStdoutPrint(bool $stdoutPrint = true): self
	 {}

	public function withControlExecute(bool $controlExecute = true): self
	 {}

	public function withCwd(?string $cwd): self
	 {}

	public function withEnv(?array $env): self
	 {}

	public function withCaptureStdout(bool $captureStdout = true): self
	 {}

	public function withCaptureStderr(bool $captureStderr = true): self
	 {}

	public function withWait(bool $wait = true): self
	 {}

	public function withTimeout(?int $timeoutSeconds): self
	 {}

	public function withPriority(?SchedulerPriority $priority): self
	 {}

	private function cloneWith(
		?ExecuteMode $mode = null,
		?bool $stdoutPrint = null,
		?bool $stderrPrint = null,
		?bool $captureStdout = null,
		?bool $captureStderr = null,
		?bool $controlExecute = null,
		?bool $stdinPipe = null,
		?bool $wait = null,
		?bool $mergeStderrToStdout = null,
		?string $cwd = null,
		?array $env = null,
		?int $timeoutSeconds = null,
		?SchedulerPriority $priority = null,
	): self  {}
}
