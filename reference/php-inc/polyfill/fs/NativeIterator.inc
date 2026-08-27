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
	{
		$this->path = $path;
		$this->option = $option ?? new IteratorOption();
		$this->open();
	}

	public function __destruct()
	{
		$this->close();
	}

	public function current(): EntityInterface
	{
		$canonical = iterCurrent($this->handle);

		return Path::of(\is_string($canonical) ? $canonical : $this->path->getPath())->entity();
	}

	public function key(): int
	{
		return $this->index;
	}

	public function next(): void
	{
		iterNext($this->handle);
		$this->index++;
	}

	public function valid(): bool
	{
		return $this->handle > 0 && iterValid($this->handle);
	}

	public function rewind(): void
	{
		$this->close();
		$this->open();
	}

	private function open(): void
	{
		$this->index = 0;
		$this->handle = (int) iterCreate(
			$this->path->getPath(),
			$this->option->recursive,
			$this->option->skipDotDirs,
		);
	}

	private function close(): void
	{
		if ($this->handle > 0) {
			iterRelease($this->handle);
			$this->handle = 0;
		}
	}
}
