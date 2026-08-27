<?php
declare(strict_types=1);

namespace raidkon\unified\exec\interfaces;

use raidkon\unified\exec\ExecuteRegisterResult;
use raidkon\unified\exec\ExecuteSpec;
use raidkon\unified\exec\interfaces\ExecuteResponseInterface;
use raidkon\unified\exec\Option;

/**
 * Hook до/после spawn: prepareCommand — до proc_open; dispatchedCommand — сразу после (stdin prefix).
 */
interface ExecuteInterfaceRegistry
{
	public function prepareCommand(ExecuteSpec $spec, Option $option): ExecuteRegisterResult;

	public function dispatchedCommand(
		ExecuteSpec $spec,
		Option $option,
		ProcessPipesInterface $pipes,
		ExecuteResponseInterface $response,
	): void;
}
