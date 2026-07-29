<?php
declare(strict_types=1);

namespace raidkon\unified\http;

/**
 * Минимальный abort-сигнал для отмены HTTP-запроса (v1).
 */
final class AbortSignal
{
	private bool $aborted = false;

	/** @var list<callable(): void> */
	private array $listeners = [];

	public function abort(): void
	 {}

	public function isAborted(): bool
	 {}

	public function onAbort(callable $listener): void
	 {}
}
