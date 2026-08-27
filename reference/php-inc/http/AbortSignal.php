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
	{
		if ($this->aborted) {
			return;
		}

		$this->aborted = true;
		foreach ($this->listeners as $listener) {
			$listener();
		}
		$this->listeners = [];
	}

	public function isAborted(): bool
	{
		return $this->aborted;
	}

	public function onAbort(callable $listener): void
	{
		if ($this->aborted) {
			$listener();

			return;
		}

		$this->listeners[] = $listener;
	}
}
