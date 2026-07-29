<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\interfaces\ExecuteResponseInterface;

/**
 * Ответ hook-а {@see ExecuteRegistry}.
 *
 * captured=false — передать изменённые spec/option следующему hook или в dispatch.
 * captured=true  — hook выполнил команду сам; response обязателен, цепочка прерывается.
 */
final class ExecuteRegisterResult
{
	public function __construct(
		public readonly bool $captured = false,
		public readonly ?ExecuteSpec $spec = null,
		public readonly ?Option $option = null,
		public readonly ?ExecuteResponseInterface $response = null,
	) {
	}

	public static function pass(): self
	{
		return new self();
	}

	public static function with(
		?ExecuteSpec $spec = null,
		?Option $option = null,
	): self {
		return new self(spec: $spec, option: $option);
	}

	public static function intercepted(ExecuteResponseInterface $response): self
	{
		return new self(captured: true, response: $response);
	}

	public function isCaptured(): bool
	{
		return $this->captured;
	}
}
