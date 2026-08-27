<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\RegistryEntryInterface;
use raidkon\unified\fs\interfaces\RegistryEntryType;
use raidkon\unified\fs\interfaces\RegistryFilesInterface;

/**
 * План inode для pack: каталоги и файлы с mode/uid/gid/size до записи тела.
 */
final class RegistryFiles implements RegistryFilesInterface
{
	/** @var list<RegistryEntryInterface> */
	private array $entries = [];

	public function addDir(string $path, int $user, int $group, int $mode, int $sizeBytes = 0): void
	{
		$this->entries[] = new RegistryEntry(
			RegistryEntryType::Dir,
			$path,
			$user,
			$group,
			$mode & 07777,
			$sizeBytes,
		);
	}

	public function addFile(string $path, int $user, int $group, int $mode, int $sizeBytes): void
	{
		$this->entries[] = new RegistryEntry(
			RegistryEntryType::File,
			$path,
			$user,
			$group,
			$mode & 07777,
			$sizeBytes,
		);
	}

	/** @return list<RegistryEntryInterface> */
	public function all(): array
	{
		return $this->entries;
	}
}
