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
	)  {}

	public function getType(): RegistryEntryType
	 {}

	public function getPath(): string
	 {}

	public function getUid(): int
	 {}

	public function getGid(): int
	 {}

	public function getMode(): int
	 {}

	public function getSizeBytes(): int
	 {}

	public function isDir(): bool
	 {}

	public function isFile(): bool
	 {}
}
