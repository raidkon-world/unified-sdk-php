<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\IteratorOption;
use raidkon\unified\fs\Path;
use function raidkon\unified\fs\handler\native\iterator\create as iterCreate;
use function raidkon\unified\fs\handler\native\iterator\current as iterCurrent;
use function raidkon\unified\fs\handler\native\iterator\next as iterNext;
use function raidkon\unified\fs\handler\native\iterator\release as iterRelease;
use function raidkon\unified\fs\handler\native\iterator\valid as iterValid;

final class NativeIterator implements PathIteratorInterface
{
	private int $handle = 0;

	private int $index = 0;

	private Path $path;

	private IteratorOption $option;

	public function __construct(Path $path, ?IteratorOption $option = null)
	 {}

	public function __destruct()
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

	private function open(): void
	 {}

	private function close(): void
	 {}
}
