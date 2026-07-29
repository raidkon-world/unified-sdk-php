<?php
declare(strict_types=1);

namespace raidkon\unified\async;

/**
 * Элемент результата {@see allSettled()}.
 *
 * @template T
 */
final class PromiseSettledResult
{
	/** @param 'fulfilled'|'rejected' $status */
	public function __construct(
		public readonly string $status,
		public readonly mixed $value = null,
		public readonly ?\Throwable $reason = null,
	) {
	}
}
