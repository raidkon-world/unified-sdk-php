<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\interfaces\StatInfoInterface;

final class EntityInfo implements EntityInfoInterface
{
	public function __construct(private PathInterface $path)
	 {}

	public function getPath(): PathInterface
	 {}

	private function entity(): EntityInterface
	 {}

	public function exists(): bool
	 {}

	public function isFile(): bool
	 {}

	public function isDir(): bool
	 {}

	public function isLink(): bool
	 {}

	public function isReadable(): bool
	 {}

	public function isWritable(): bool
	 {}

	public function isExecutable(): bool
	 {}

	public function getSize(): ?int
	 {}

	public function getType(): ?PathType
	 {}

	public function getMimeContentType(): ?string
	 {}

	public function getModificationTime(): ?int
	 {}

	public function getAccessTime(): ?int
	 {}

	public function getMetadataChangeTime(): ?int
	 {}

	public function getPerms(): ?int
	 {}

	public function getOwner(): ?int
	 {}

	public function getGroup(): ?int
	 {}

	public function getInode(): ?int
	 {}

	public function getStat(): ?StatInfoInterface
	 {}

	public function getLstat(): ?StatInfoInterface
	 {}

	public function getLinkTarget(): ?string
	 {}

	public function getLinkInfo(): ?int
	 {}
}
