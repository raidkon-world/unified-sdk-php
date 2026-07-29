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
	 {}

	public static function unregisterExecute(ExecuteInterfaceRegistry|string $registration): bool
	 {}

	public static function dispatch(ExecuteSpec $spec, Option $option): ExecuteRegisterDispatch
	 {}

	public static function dispatchedCommand(
		ExecuteSpec $spec,
		Option $option,
		ProcessPipesInterface $pipes,
		ExecuteResponseInterface $response,
	): void  {}
}
