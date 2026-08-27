<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

/**
 * Вход hook-цепочки {@see ExecuteRegistry}.
 */
final class ExecuteRegisterEvent
{
	public function __construct(
		public readonly ExecuteSpec $spec,
		public readonly Option $option,
	) {
	}
}
