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
	{
		$fiber = new \Fiber(function () use ($executor): void {
			try {
				$executor(
					function (mixed $value = null): void {
						$this->resolve($value);
					},
					function (\Throwable $reason): void {
						$this->reject($reason);
					},
				);
			} catch (\Throwable $e) {
				$this->reject($e);
			}
		});

		EventLoop::schedule($fiber);
		EventLoop::pump();
	}

	/**
	 * Promise без executor-fiber (таймеры, комбинаторы).
	 *
	 * @param callable(callable(T|null): void, callable(\Throwable): void): void $init
	 * @return self<T>
	 */
	public static function deferred(callable $init): self
	{
		$promise = self::newPending();
		$init(
			function (mixed $value = null) use ($promise): void {
				$promise->resolve($value);
			},
			function (\Throwable $reason) use ($promise): void {
				$promise->reject($reason);
			},
		);

		return $promise;
	}

	/** @return self<T> */
	public static function resolved(mixed $value): self
	{
		$promise = self::newPending();
		$promise->resolve($value);

		return $promise;
	}

	public function isPending(): bool
	{
		return $this->pending;
	}

	public function isFulfilled(): bool
	{
		return !$this->pending && $this->fulfilled;
	}

	public function isRejected(): bool
	{
		return !$this->pending && !$this->fulfilled;
	}

	public function data(): mixed
	{
		$this->ensureSettled();

		if (!$this->isFulfilled()) {
			throw new \LogicException('promise is not fulfilled');
		}

		return $this->value;
	}

	public function error(): \Throwable
	{
		$this->ensureSettled();

		if (!$this->isRejected()) {
			throw new \LogicException('promise is not rejected');
		}

		return $this->reason ?? new \LogicException('promise rejected without reason');
	}

	protected function ensureSettled(): void
	{
		if ($this->pending && \function_exists('__st_wire_promise_settle')) {
			\__st_wire_promise_settle($this);
		}
	}

	public function suspend(\Fiber $fiber): void
	{
		$this->waiters[] = $fiber;
	}

	/** @param callable(self): void $listener */
	public function onSettled(callable $listener): void
	{
		if (!$this->pending) {
			$listener($this);

			return;
		}

		$this->onSettle[] = $listener;
	}

	public function resolve(mixed $value = null): void
	{
		$this->settle(true, $value);
	}

	public function reject(\Throwable $reason): void
	{
		$this->settle(false, $reason);
	}

	private function settle(bool $fulfilled, mixed $payload): void
	{
		if (!$this->pending) {
			return;
		}

		$this->pending = false;
		$this->fulfilled = $fulfilled;

		if ($fulfilled) {
			$this->value = $payload;
		} else {
			$this->reason = $payload instanceof \Throwable
				? $payload
				: new \Exception((string) $payload);
		}

		foreach ($this->waiters as $fiber) {
			EventLoop::schedule($fiber);
		}
		$this->waiters = [];

		foreach ($this->onSettle as $listener) {
			$listener($this);
		}
		$this->onSettle = [];
	}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<array<int|string, T>>
	 */
	public static function all(array $promises): self
	{
		return self::deferred(function (callable $resolve, callable $reject) use ($promises): void {
			$count = \count($promises);
			if ($count === 0) {
				$resolve([]);

				return;
			}

			/** @var array<int|string, T> $results */
			$results = [];
			$done = 0;
			$settled = false;

			foreach ($promises as $index => $promise) {
				self::observe($promise, function (PromiseInterface $settledPromise) use (
					$index,
					&$results,
					&$done,
					$count,
					$resolve,
					$reject,
					$promises,
					&$settled,
				): void {
					if ($settled) {
						return;
					}
					if ($settledPromise->isRejected()) {
						$settled = true;
						foreach ($promises as $other) {
							if ($other instanceof CallPromiseInterface && $other->isPending()) {
								$other->cancel();
							}
						}
						$reject($settledPromise->error());

						return;
					}

					$results[$index] = $settledPromise->data();
					if (++$done === $count) {
						$settled = true;
						\ksort($results);
						$resolve($results);
					}
				});
			}
		});
	}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<T>
	 */
	public static function any(array $promises): self
	{
		return self::deferred(function (callable $resolve, callable $reject) use ($promises): void {
			if ($promises === []) {
				$reject(new \LogicException('any() requires at least one promise'));

				return;
			}

			$count = \count($promises);
			$rejected = 0;
			$settled = false;

			foreach ($promises as $promise) {
				self::observe($promise, function (PromiseInterface $settledPromise) use (
					&$rejected,
					$count,
					$resolve,
					$reject,
					&$settled,
				): void {
					if ($settled) {
						return;
					}
					if ($settledPromise->isFulfilled()) {
						$settled = true;
						$resolve($settledPromise->data());

						return;
					}

					if (++$rejected === $count) {
						$settled = true;
						$reject(new \LogicException('all promises rejected'));
					}
				});
			}
		});
	}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<PromiseSettledResult<T>[]>
	 */
	public static function allSettled(array $promises): self
	{
		return self::deferred(function (callable $resolve) use ($promises): void {
			$count = \count($promises);
			if ($count === 0) {
				$resolve([]);

				return;
			}

			/** @var array<int, PromiseSettledResult<T>> $results */
			$results = [];
			$done = 0;

			foreach ($promises as $index => $promise) {
				self::observe($promise, function (PromiseInterface $settled) use (
					$index,
					&$results,
					&$done,
					$count,
					$resolve,
				): void {
					if ($settled->isFulfilled()) {
						$results[$index] = new PromiseSettledResult('fulfilled', $settled->data());
					} else {
						$results[$index] = new PromiseSettledResult('rejected', reason: $settled->error());
					}

					if (++$done === $count) {
						\ksort($results);
						$resolve(\array_values($results));
					}
				});
			}
		});
	}

	/**
	 * @param PromiseInterface<T>[] $promises
	 * @return self<T>
	 */
	public static function race(array $promises): self
	{
		return self::deferred(function (callable $resolve, callable $reject) use ($promises): void {
			if ($promises === []) {
				$reject(new \LogicException('race() requires at least one promise'));

				return;
			}

			$settled = false;
			$finish = function (bool $fulfilled, mixed $payload) use (&$settled, $resolve, $reject): void {
				if ($settled) {
					return;
				}
				$settled = true;
				if ($fulfilled) {
					$resolve($payload);
				} else {
					$reject($payload instanceof \Throwable ? $payload : new \Exception((string) $payload));
				}
			};

			foreach ($promises as $promise) {
				self::observe($promise, function (PromiseInterface $settled) use ($finish): void {
					if ($settled->isFulfilled()) {
						$finish(true, $settled->data());
					} else {
						$finish(false, $settled->error());
					}
				});
			}
		});
	}

	private static function observe(PromiseInterface $promise, callable $listener): void
	{
		if (!$promise->isPending()) {
			$listener($promise);

			return;
		}

		if (!$promise instanceof self) {
			throw new \InvalidArgumentException('polyfill async supports only polyfill Promise instances');
		}

		$promise->onSettled($listener);
	}

	/** @return self<T> */
	private static function newPending(): self
	{
		/** @var self<T> $promise */
		$promise = (new \ReflectionClass(self::class))->newInstanceWithoutConstructor();
		$promise->pending = true;
		$promise->fulfilled = false;
		$promise->waiters = [];
		$promise->onSettle = [];

		return $promise;
	}
}
