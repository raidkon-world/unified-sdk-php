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
	{
		return spl_path_info($this->getPathname());
	}

	public function isFile(): bool
	{
		return $this->entryInfo()->isFile();
	}

	public function isDir(): bool
	{
		return $this->entryInfo()->isDir();
	}

	public function isLink(): bool
	{
		return $this->entryInfo()->isLink();
	}

	public function getSize(): int|false
	{
		$size = $this->entryInfo()->getSize();

		return $size !== null ? $size : false;
	}

	public function getMTime(): int
	{
		return (int) ($this->entryInfo()->getModificationTime() ?? 0);
	}

	public function getPerms(): int
	{
		return (int) ($this->entryInfo()->getPerms() ?? 0);
	}
}
