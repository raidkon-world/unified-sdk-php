<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec\interfaces;

/**
 * Hook after {@see ProcPipeOrphanRegistry} releases the last orphan pipe.
 */
interface OrphanReleaseHookInterface
{
	public function onOrphanPipesReleased(): void;
}
