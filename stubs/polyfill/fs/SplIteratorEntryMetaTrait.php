<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\interfaces\EntityInfoInterface;

/**
 * DirectoryIterator держит parent::__construct('.') — нативный SplFileInfo::getSize()
 * читает cwd, а не {@see getPathname()}. Метаданные — через spl_path_info().
 */
trait SplIteratorEntryMetaTrait
{
	private function entryInfo(): EntityInfoInterface
	 {}

	public function isFile(): bool
	 {}

	public function isDir(): bool
	 {}

	public function isLink(): bool
	 {}

	public function getSize(): int|false
	 {}

	public function getMTime(): int
	 {}

	public function getPerms(): int
	 {}
}
