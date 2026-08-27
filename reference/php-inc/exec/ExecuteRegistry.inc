<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\interfaces\ExecuteInterfaceRegistry;
use raidkon\unified\exec\interfaces\ExecuteResponseInterface;
use raidkon\unified\exec\interfaces\ProcessPipesInterface;

/**
 * Реестр hook-ов перед {@see Execute::dispatch()} и после proc_open.
 */
final class ExecuteRegistry
{
	/** @var list<array{id: string, handler: ExecuteInterfaceRegistry}> */
	private static array $handlers = [];

	public static function registerExecute(ExecuteInterfaceRegistry $handler): string
	{
		$id = \spl_object_hash($handler) . ':' . \uniqid('', true);
		self::$handlers[] = [
			'id' => $id,
			'handler' => $handler,
		];

		return $id;
	}

	public static function unregisterExecute(ExecuteInterfaceRegistry|string $registration): bool
	{
		if ($registration instanceof ExecuteInterfaceRegistry) {
			foreach (self::$handlers as $index => $entry) {
				if ($entry['handler'] === $registration) {
					unset(self::$handlers[$index]);
					self::$handlers = \array_values(self::$handlers);

					return true;
				}
			}

			return false;
		}

		foreach (self::$handlers as $index => $entry) {
			if ($entry['id'] === $registration) {
				unset(self::$handlers[$index]);
				self::$handlers = \array_values(self::$handlers);

				return true;
			}
		}

		return false;
	}

	public static function dispatch(ExecuteSpec $spec, Option $option): ExecuteRegisterDispatch
	{
		foreach (self::$handlers as $entry) {
			$result = $entry['handler']->prepareCommand($spec, $option);
			if (!$result instanceof ExecuteRegisterResult) {
				continue;
			}

			if ($result->isCaptured()) {
				if ($result->response === null) {
					throw new \LogicException('ExecuteRegistry hook with captured=true must return response');
				}

				return ExecuteRegisterDispatch::intercepted($spec, $option, $result->response);
			}

			$spec = $result->spec ?? $spec;
			$option = $result->option ?? $option;
		}

		return ExecuteRegisterDispatch::continuing($spec, $option);
	}

	public static function dispatchedCommand(
		ExecuteSpec $spec,
		Option $option,
		ProcessPipesInterface $pipes,
		ExecuteResponseInterface $response,
	): void {
		foreach (self::$handlers as $entry) {
			$entry['handler']->dispatchedCommand($spec, $option, $pipes, $response);
		}
	}
}
