<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\exceptions\RuntimeException;
use raidkon\unified\fs\Path;

/** Обёртка над dir(), не SPL DirectoryIterator. Листинг через Path::entities() / FsRegistry. */
class Directory extends \Directory
{
	/** @var list<string> */
	private array $entries;

	private int $position = 0;

	public function __construct(string $path)
	 {}

	public function read(): string|false
	 {}

	public function rewind(): void
	 {}

	public function close(): void
	 {}
}
