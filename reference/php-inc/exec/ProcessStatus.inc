<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/**
 * Снимок состояния {@see interfaces\ExecuteProcessInterface}.
 */
final class ProcessStatus
{
	public function __construct(
		public readonly ProcessState $state,
		public readonly int $pid,
		public readonly int $exitCode,
		public readonly int $termSignal,
		public readonly int $stopSignal,
		public readonly string $command,
	) {
	}

	public function isRunning(): bool
	{
		return $this->state === ProcessState::Running;
	}

	/**
	 * @param array{command: string, pid: int, running: bool, signaled: bool, stopped: bool, exitcode: int, termsig: int, stopsig: int} $raw
	 */
	public static function fromProcArray(array $raw): self
	{
		$state = match (true) {
			($raw['running'] ?? false) === true => ProcessState::Running,
			($raw['stopped'] ?? false) === true => ProcessState::Stopped,
			($raw['signaled'] ?? false) === true => ProcessState::Signaled,
			default => ProcessState::Exited,
		};

		return new self(
			state: $state,
			pid: (int) ($raw['pid'] ?? -1),
			exitCode: (int) ($raw['exitcode'] ?? -1),
			termSignal: (int) ($raw['termsig'] ?? 0),
			stopSignal: (int) ($raw['stopsig'] ?? 0),
			command: (string) ($raw['command'] ?? ''),
		);
	}

	public static function unknown(): self
	{
		return new self(
			state: ProcessState::Unknown,
			pid: -1,
			exitCode: -1,
			termSignal: 0,
			stopSignal: 0,
			command: '',
		);
	}

	/** Polyfill proc_get_status: обратный маппинг в PHP-массив. */
	public function toProcArray(): array
	{
		return [
			'command' => $this->command,
			'pid' => $this->pid,
			'running' => $this->state === ProcessState::Running,
			'signaled' => $this->state === ProcessState::Signaled,
			'stopped' => $this->state === ProcessState::Stopped,
			'exitcode' => $this->exitCode,
			'termsig' => $this->termSignal,
			'stopsig' => $this->stopSignal,
		];
	}
}
