<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\async;

use raidkon\unified\async\interfaces\CallPromiseInterface;
use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\async\PromiseSettledResult;

/**
 * Fiber-aware Promise с executor-конструктором (resolve / reject).
 *
 * @template T
 * @implements PromiseInterface<T>
 */
class Promise implements PromiseInterface
{
	private bool $pending = true;

	private bool $fulfilled = false;

	/** @var T|null */
	private mixed $value = null;

	private ?\Throwable $reason = null;

	/** @var list<\Fiber> */
	private array $waiters = [];

	/** @var list<callable(self): void> */
	private array $onSettle = [];

	public function __construct(callable $executor)
	 {}

	/**
	 * Promise без executor-fiber (таймеры, комбинаторы).
	 *
	 * @param callable(callable(T|null): void, callable(\Throwable): void): void $init
	 * @return self<T>
	 */
	public static function deferred(callable $init): self
	 {}

	/** @return self<T> */
	public static function resolved(mixed $value): self
	 {}

	public function isPending(): bool
	 {}

	public function isFulfilled(): bool
	 {}

	public function isRejected(): bool
	 {}

	public function data(): mixed
	 {}

	public function error(): \Throwable
	 {}

	protected function ensureSettled(): void
	 {}

	public function suspend(\Fiber $fiber): void
	 {}

	/** @param callable(self): void $listener */
	public function onSettled(callable $listener): void
	 {}

	public function resolve(mixed $value = null): void
	 {}

	public function reject(\Throwable $reason): void
	 {}

	private function settle(bool $fulfilled, mixed $payload): void
	 {}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<array<int|string, T>>
	 */
	public static function all(array $promises): self
	 {}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<T>
	 */
	public static function any(array $promises): self
	 {}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<PromiseSettledResult<T>[]>
	 */
	public static function allSettled(array $promises): self
	 {}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<T>
	 */
	public static function race(array $promises): self
	 {}

	private static function observe(PromiseInterface $promise, callable $listener): void
	 {}

	/** @return self<T> */
	private static function newPending(): self
	 {}
}
