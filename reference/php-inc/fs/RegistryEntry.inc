<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\RegistryEntryInterface;
use raidkon\unified\fs\interfaces\RegistryEntryType;

final readonly class RegistryEntry implements RegistryEntryInterface
{
	public function __construct(
		private RegistryEntryType $type,
		private string $path,
		private int $uid,
		private int $gid,
		private int $mode,
		private int $sizeBytes,
	) {
	}

	public function getType(): RegistryEntryType
	{
		return $this->type;
	}

	public function getPath(): string
	{
		return $this->path;
	}

	public function getUid(): int
	{
		return $this->uid;
	}

	public function getGid(): int
	{
		return $this->gid;
	}

	public function getMode(): int
	{
		return $this->mode;
	}

	public function getSizeBytes(): int
	{
		return $this->sizeBytes;
	}

	public function isDir(): bool
	{
		return $this->type === RegistryEntryType::Dir;
	}

	public function isFile(): bool
	{
		return $this->type === RegistryEntryType::File;
	}
}
