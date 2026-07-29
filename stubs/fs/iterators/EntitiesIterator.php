<?php
declare(strict_types=1);

namespace raidkon\unified\fs\iterators;

use raidkon\unified\fs\FsRegistry;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\IteratorOption;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\Path;

/** Рекурсивный обход потомков пути; FS отдаёт только прямых детей. */
final class EntitiesIterator implements PathIteratorInterface
{
	private int $index = 0;

	private IteratorOption $option;

	private PathInterface $rootPath;

	private PathIteratorInterface $iterator;

	/** @var list<PathIteratorInterface> */
	private array $iteratorStack = [];

	public function __construct(
		PathInterface $rootPath,
		?IteratorOption $option = null,
		private ?FsInterface $fs = null,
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

	private function reset(): void
	 {}

	private function resumeAfterExhausted(): void
	 {}
}
