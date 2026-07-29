<?php
declare(strict_types=1);

namespace raidkon\unified\fs\iterators;

use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\Path;

/** Листинг прямых детей каталога. */
final class ListIterator implements PathIteratorInterface
{
	private int $index = 0;

	/** @param list<string> $children */
	public function __construct(private array $children)
	 {}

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
}
