<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exceptions\exec\TimeoutException;
use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\polyfill\exec\Native;
use raidkon\unified\exec\interfaces\ExecuteResponseInterface;

/**
 * Унифицированный слой выполнения команд (C-runtime, портативный API).
 */
final class Execute
{
	private ?ExecuteSpec $spec = null;
	private ?ExecuteResponseInterface $lastResponse = null;
	private ?ExecuteProcessInterface $process = null;

	public function __construct(
		private readonly ?Option $option = null,
	)  {}

	public static function of(ExecuteSpec $spec, ?Option $option = null): self
	 {}

	public static function with(?Option $option = null): self
	 {}

	public static function run(ExecuteSpec $spec, ?Option $option = null): ExecuteResponseInterface
	 {}

    /**
     * Меняет scheduler priority **host-процесса** — runtime, в котором работает библиотека
     * (PHP-интерпретатор и т.д.).
     */
    public static function setHostPriority(SchedulerPriority $priority): bool
     {}

	public function setSpec(ExecuteSpec $spec): self
	 {}

	public function getSpec(): ?ExecuteSpec
	 {}

	public function execute(): ExecuteResponseInterface
	 {}

	public function getLastResponse(): ?ExecuteResponseInterface
	 {}

	public function getProcess(): ?ExecuteProcessInterface
	 {}

	private static function hostPriorityBridgeIncrement(SchedulerPriority $priority): int
	 {}

	/** C-runtime через {@see Native} (оригинальные PHP internal handlers). */
	private static function dispatch(ExecuteSpec $spec, Option $option): ExecuteResponseInterface
	 {}

	private static function buildShellCommand(ExecuteSpec $spec, Option $option): string
	 {}

	private static function runControlled(ExecuteSpec $spec, Option $option): ExecuteResponseInterface
	 {}

	private static function waitForProcess(ExecuteProcessInterface $process, int $timeoutSeconds): void
	 {}
}
