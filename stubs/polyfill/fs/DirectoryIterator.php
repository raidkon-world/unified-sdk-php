<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\Path;

class DirectoryIterator extends \DirectoryIterator
{
	use SplIteratorBasenameTrait;
	use SplIteratorEntryMetaTrait;

	private string $path;

	/** @var list<string> */
	private array $entries;

	private int $position = 0;

	public function __construct(string $path)
	 {}

	public function rewind(): void
	 {}

	public function next(): void
	 {}

	public function valid(): bool
	 {}

	public function key(): int
	 {}

	public function isDot(): bool
	 {}

	public function getFilename(): string
	 {}

	public function getPathname(): string
	 {}

	public function getPath(): string
	 {}

	public function current(): self
	 {}
}
