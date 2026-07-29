<?php
declare(strict_types=1);

namespace raidkon\unified\async\interfaces;

/**
 * Async Promise: pending / fulfilled / rejected.
 *
 * @template T
 */
interface PromiseInterface
{
	public function isPending(): bool;

	public function isFulfilled(): bool;

	public function isRejected(): bool;

	/** @return T */
	public function data(): mixed;

	/**
	 * Причина reject. Только при {@see isRejected()}; иначе throw.
	 */
	public function error(): \Throwable;
}
