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
	{
	}

	public function current(): EntityInterface
	{
		return Path::of($this->children[$this->index])->entity();
	}

	public function key(): int
	{
		return $this->index;
	}

	public function next(): void
	{
		$this->index++;
	}

	public function valid(): bool
	{
		return isset($this->children[$this->index]);
	}

	public function rewind(): void
	{
		$this->index = 0;
	}
}
