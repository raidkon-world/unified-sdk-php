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
	{
		$path = spl_path($path);
		if (!Path::of($path)->entity()->isDir()) {
			throw new RuntimeException('Cannot open directory: ' . $path);
		}

		$this->entries = spl_dir_entries($path);
	}

	public function read(): string|false
	{
		if ($this->position >= \count($this->entries)) {
			return false;
		}

		return $this->entries[$this->position++];
	}

	public function rewind(): void
	{
		$this->position = 0;
	}

	public function close(): void
	{
		$this->entries = [];
		$this->position = 0;
	}
}
