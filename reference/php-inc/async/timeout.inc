<?php
declare(strict_types=1);

namespace raidkon\unified\async;

use raidkon\unified\async\exceptions\TimeoutException;
use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\async\Promise;

if (!\function_exists(__NAMESPACE__ . '\\timeout')) {
	/**
	 * @template T
	 * @param PromiseInterface<T> $promise
	 * @return PromiseInterface<T>
	 */
	function timeout(PromiseInterface $promise, ?int $timeoutMs = null): PromiseInterface
	{
		if ($timeoutMs === null || $timeoutMs <= 0) {
			return $promise;
		}

		if (!$promise instanceof Promise) {
			throw new \InvalidArgumentException('timeout() supports polyfill Promise instances only');
		}

		$timeoutPromise = Promise::deferred(static function (callable $resolve, callable $reject) use ($timeoutMs): void {
			\raidkon\unified\polyfill\async\EventLoop::defer(
				$timeoutMs,
				static function () use ($reject): void {
					$reject(new TimeoutException('async operation timed out'));
				},
			);
		});

		return Promise::race([$promise, $timeoutPromise]);
	}
}
