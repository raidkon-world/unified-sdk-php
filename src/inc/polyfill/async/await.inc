<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\async;

use raidkon\unified\async\interfaces\PromiseInterface;

/**
 * Ожидание settle promise в fiber-runtime или блокирующий poll в sync-контексте.
 *
 * @template T
 * @param PromiseInterface<T> $promise
 * @return T
 */
function await(PromiseInterface $promise): mixed
{
	if (!$promise->isPending()) {
		return $promise->isFulfilled() ? $promise->data() : throw $promise->error();
	}

	if (!$promise instanceof Promise) {
		throw new \InvalidArgumentException('await() supports polyfill Promise instances only');
	}

	$fiber = \Fiber::getCurrent();
	if ($fiber === null) {
		EventLoop::runUntil(static fn(): bool => !$promise->isPending());

		return $promise->isFulfilled() ? $promise->data() : throw $promise->error();
	}

	$promise->suspend($fiber);
	\Fiber::suspend();

	return $promise->isFulfilled() ? $promise->data() : throw $promise->error();
}
