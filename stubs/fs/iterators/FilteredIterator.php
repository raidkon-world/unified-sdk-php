<?php
declare(strict_types=1);

namespace raidkon\unified\fs\iterators;

use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;

final class FilteredIterator implements PathIteratorInterface
{
	private int $position = 0;

	private int $iteratorIndex = 0;

	private ?PathIteratorInterface $inner = null;

	private ?EntityInterface $current = null;

	/** @var list<PathIteratorInterface> */
	private array $iterators;

	/**
	 * @param list<PathIteratorInterface>|PathIteratorInterface $iterators
	 */
	public function __construct(
		array|PathIteratorInterface $iterators,
		private \Closure $filter,
	)  {}

	public function current(): EntityInterface
	 {}

	public function key(): int
	 {}

	public function next(): void
	 {}

	public function valid(): bool
	 {}

	public function rewind(): void
	 {}

	private function activateIterator(int $index): void
	 {}

	private function advance(): void
	 {}
}
