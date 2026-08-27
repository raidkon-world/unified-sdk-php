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
	) {
	}

	public static function of(ExecuteSpec $spec, ?Option $option = null): self
	{
		return (new self($option))->setSpec($spec);
	}

	public static function with(?Option $option = null): self
	{
		return new self($option);
	}

	public static function run(ExecuteSpec $spec, ?Option $option = null): ExecuteResponseInterface
	{
		return self::of($spec, $option)->execute();
	}

    /**
     * Меняет scheduler priority **host-процесса** — runtime, в котором работает библиотека
     * (PHP-интерпретатор и т.д.).
     */
    public static function setHostPriority(SchedulerPriority $priority): bool
    {
        $increment = self::hostPriorityBridgeIncrement($priority);
        if ($increment === 0) {
            return true;
        }

        return (bool) Native::call('proc_nice', [$increment]);
    }

	public function setSpec(ExecuteSpec $spec): self
	{
		$this->spec = $spec;

		return $this;
	}

	public function getSpec(): ?ExecuteSpec
	{
		return $this->spec;
	}

	public function execute(): ExecuteResponseInterface
	{
		$option = $this->option ?? Option::defaults();
		$spec = $this->spec ?? throw new \LogicException('spec not set');

		$hook = ExecuteRegistry::dispatch($spec, $option);

		if ($hook->isCaptured()) {
			$this->lastResponse = $hook->response;
			$this->process = $this->lastResponse?->getProcess();

			if ($option->controlExecute && $this->process !== null) {
				$pipes = $this->process->getPipes();
				if ($pipes !== null && $this->lastResponse !== null) {
					ExecuteRegistry::dispatchedCommand($spec, $option, $pipes, $this->lastResponse);
				}
			}

			return $this->lastResponse;
		}

		$this->lastResponse = self::dispatch($hook->spec, $hook->option);
		$this->process = $this->lastResponse->getProcess();

		return $this->lastResponse;
	}

	public function getLastResponse(): ?ExecuteResponseInterface
	{
		return $this->lastResponse;
	}

	public function getProcess(): ?ExecuteProcessInterface
	{
		return $this->process;
	}

	private static function hostPriorityBridgeIncrement(SchedulerPriority $priority): int
	{
		return match ($priority) {
			SchedulerPriority::Lowest => 10,
			SchedulerPriority::Low => 3,
			SchedulerPriority::Normal => 0,
			SchedulerPriority::High => -3,
			SchedulerPriority::Highest => -8,
		};
	}

	/** C-runtime через {@see Native} (оригинальные PHP internal handlers). */
	private static function dispatch(ExecuteSpec $spec, Option $option): ExecuteResponseInterface
	{
		if ($option->controlExecute) {
			return self::runControlled($spec, $option);
		}

		$shell = self::buildShellCommand($spec, $option);

		if ($option->stdoutPrint && !$option->captureStdout) {
			$exitCode = 0;
			Native::call('passthru', [$shell, &$exitCode]);

			return new ExecuteResponse(exitCode: $exitCode, mode: $option->mode);
		}

		$lines = [];
		$exitCode = 0;
		$stdout = '';

		if ($option->captureStdout || $option->captureStderr) {
			if ($option->stdoutPrint) {
				Native::call('passthru', [$shell, &$exitCode]);
			} else {
				Native::call('exec', [$shell, &$lines, &$exitCode]);
				$stdout = $lines === [] ? '' : \implode("\n", $lines);
			}
		}

		return new ExecuteResponse(
			exitCode: $exitCode,
			stdout: $stdout,
			mode: $option->mode,
		);
	}

	private static function buildShellCommand(ExecuteSpec $spec, Option $option): string
	{
		$shell = $spec->shell;
		if ($option->captureStderr && !$option->controlExecute && !$option->stderrPrint) {
			$shell .= ' 2>&1';
		}

		return $shell;
	}

	private static function runControlled(ExecuteSpec $spec, Option $option): ExecuteResponseInterface
	{
		$executeProcess = \raidkon\unified\polyfill\exec\NativeProxy::run($spec, $option);
		if ($executeProcess === null) {
			return new ExecuteResponse(exitCode: 1, mode: $option->mode);
		}

		$processPipes = $executeProcess->getPipes();
		if ($processPipes === null) {
			return new ExecuteResponse(exitCode: 1, mode: $option->mode);
		}

		$response = new ExecuteResponse(
			exitCode: 0,
			process: $executeProcess,
			mode: $option->mode,
		);

		ExecuteRegistry::dispatchedCommand($spec, $option, $processPipes, $response);

		if ($option->wait) {
			if ($option->timeoutSeconds !== null) {
				self::waitForProcess($executeProcess, $option->timeoutSeconds);
			}

			$stdout = '';
			$stderr = '';

			if ($option->captureStdout && $processPipes->hasStdout()) {
				$stdout = $processPipes->getStdout()->read(0);
			}

			if ($option->captureStderr && !$option->mergeStderrToStdout && $processPipes->hasStderr()) {
				$stderr = $processPipes->getStderr()->read(0);
			}

			$exitCode = $executeProcess->close();

			return new ExecuteResponse(
				exitCode: $exitCode,
				stdout: $stdout,
				stderr: $stderr,
				process: null,
				mode: $option->mode,
			);
		}

		return $response;
	}

	private static function waitForProcess(ExecuteProcessInterface $process, int $timeoutSeconds): void
	{
		$deadline = \microtime(true) + $timeoutSeconds;

		while ($process->isRunning()) {
			if (\microtime(true) >= $deadline) {
				$process->kill();
				$process->close();
				throw new TimeoutException('process timed out after ' . $timeoutSeconds . 's');
			}

			\usleep(10_000);
		}
	}
}
