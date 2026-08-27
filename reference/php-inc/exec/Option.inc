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
	) {
	}

	public static function defaults(): self
	{
		return new self();
	}

	public function withMode(ExecuteMode $mode): self
	{
		return $this->cloneWith(mode: $mode);
	}

	public function withStdoutPrint(bool $stdoutPrint = true): self
	{
		return $this->cloneWith(stdoutPrint: $stdoutPrint);
	}

	public function withControlExecute(bool $controlExecute = true): self
	{
		return $this->cloneWith(controlExecute: $controlExecute);
	}

	public function withCwd(?string $cwd): self
	{
		return $this->cloneWith(cwd: $cwd);
	}

	public function withEnv(?array $env): self
	{
		return $this->cloneWith(env: $env);
	}

	public function withCaptureStdout(bool $captureStdout = true): self
	{
		return $this->cloneWith(captureStdout: $captureStdout);
	}

	public function withCaptureStderr(bool $captureStderr = true): self
	{
		return $this->cloneWith(captureStderr: $captureStderr);
	}

	public function withWait(bool $wait = true): self
	{
		return $this->cloneWith(wait: $wait);
	}

	public function withTimeout(?int $timeoutSeconds): self
	{
		return $this->cloneWith(timeoutSeconds: $timeoutSeconds);
	}

	public function withPriority(?SchedulerPriority $priority): self
	{
		return $this->cloneWith(priority: $priority);
	}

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
	): self {
		return new self(
			mode: $mode ?? $this->mode,
			stdoutPrint: $stdoutPrint ?? $this->stdoutPrint,
			stderrPrint: $stderrPrint ?? $this->stderrPrint,
			captureStdout: $captureStdout ?? $this->captureStdout,
			captureStderr: $captureStderr ?? $this->captureStderr,
			controlExecute: $controlExecute ?? $this->controlExecute,
			stdinPipe: $stdinPipe ?? $this->stdinPipe,
			wait: $wait ?? $this->wait,
			mergeStderrToStdout: $mergeStderrToStdout ?? $this->mergeStderrToStdout,
			cwd: $cwd ?? $this->cwd,
			env: $env ?? $this->env,
			timeoutSeconds: $timeoutSeconds ?? $this->timeoutSeconds,
			priority: $priority ?? $this->priority,
		);
	}
}
