<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\interfaces\ExecuteResponseInterface;

/** Результат {@see ExecuteRegistry::dispatch()}. */
final class ExecuteRegisterDispatch
{
	public function __construct(
		public readonly ExecuteSpec $spec,
		public readonly Option $option,
		public readonly bool $captured = false,
		public readonly ?ExecuteResponseInterface $response = null,
	) {
	}

	public static function continuing(ExecuteSpec $spec, Option $option): self
	{
		return new self($spec, $option);
	}

	public static function intercepted(
		ExecuteSpec $spec,
		Option $option,
		ExecuteResponseInterface $response,
	): self {
		return new self($spec, $option, captured: true, response: $response);
	}

	public function isCaptured(): bool
	{
		return $this->captured;
	}
}
