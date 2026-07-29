<?php
declare(strict_types=1);

namespace raidkon\unified\async\interfaces;

/**
 * Promise с отменой in-flight операции.
 *
 * @template T
 * @extends PromiseInterface<T>
 */
interface CallPromiseInterface extends PromiseInterface
{
	public function cancel(): void;
}
