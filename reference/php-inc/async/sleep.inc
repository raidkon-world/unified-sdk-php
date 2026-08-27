<?php
declare(strict_types=1);

namespace raidkon\unified\async;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\async\EventLoop;
use raidkon\unified\polyfill\async\Promise;

if (!\function_exists(__NAMESPACE__ . '\\sleep')) {
	/**
	 * Пауза на ms миллисекунд.
	 *
	 * @return PromiseInterface<void>
	 */
	function sleep(int $ms): PromiseInterface
	{
		if ($ms < 0) {
			throw new \InvalidArgumentException('sleep(): ms must be >= 0');
		}

		if (\Fiber::getCurrent() === null) {
			if ($ms > 0) {
				\usleep($ms * 1000);
			}

			return Promise::resolved(null);
		}

		return Promise::deferred(static function (callable $resolve) use ($ms): void {
			EventLoop::defer($ms, static function () use ($resolve): void {
				$resolve(null);
			});
		});
	}
}
