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
	)  {}

	public function isRunning(): bool
	 {}

	/**
	 * @param array{command: string, pid: int, running: bool, signaled: bool, stopped: bool, exitcode: int, termsig: int, stopsig: int} $raw
	 */
	public static function fromProcArray(array $raw): self
	 {}

	public static function unknown(): self
	 {}

	/** Polyfill proc_get_status: обратный маппинг в PHP-массив. */
	public function toProcArray(): array
	 {}
}
