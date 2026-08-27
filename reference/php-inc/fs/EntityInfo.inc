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
	{
	}

	public function getPath(): PathInterface
	{
		return $this->path;
	}

	private function entity(): EntityInterface
	{
		return $this->path->entity();
	}

	public function exists(): bool
	{
		return (bool) $this->entity()->exists();
	}

	public function isFile(): bool
	{
		return (bool) $this->entity()->isFile();
	}

	public function isDir(): bool
	{
		return (bool) $this->entity()->isDir();
	}

	public function isLink(): bool
	{
		return (bool) $this->entity()->isLink();
	}

	public function isReadable(): bool
	{
		return (bool) $this->entity()->isReadable();
	}

	public function isWritable(): bool
	{
		return (bool) $this->entity()->isWritable();
	}

	public function isExecutable(): bool
	{
		return (bool) $this->entity()->isExecutable();
	}

	public function getSize(): ?int
	{
		if (!$this->isFile()) {
			return null;
		}

		$size = $this->getStat()?->size;

		return $size !== null ? (int) $size : null;
	}

	public function getType(): ?PathType
	{
		$fromStat = $this->getStat()?->pathType();
		if ($fromStat !== null && $fromStat !== PathType::Unknown) {
			return $fromStat;
		}

		$entity = $this->entity();
		if ($entity->isLink()) {
			return PathType::Link;
		}
		if ($entity->isDir()) {
			return PathType::Dir;
		}
		if ($entity->isFile()) {
			return PathType::File;
		}

		return null;
	}

	public function getMimeContentType(): ?string
	{
		return $this->entity()->getMimeContentType();
	}

	public function getModificationTime(): ?int
	{
		$mtime = $this->getStat()?->mtime;

		return $mtime !== null ? (int) $mtime : null;
	}

	public function getAccessTime(): ?int
	{
		$atime = $this->getStat()?->atime;

		return $atime !== null ? (int) $atime : null;
	}

	public function getMetadataChangeTime(): ?int
	{
		$ctime = $this->getStat()?->ctime;

		return $ctime !== null ? (int) $ctime : null;
	}

	public function getPerms(): ?int
	{
		return $this->getStat()?->perms();
	}

	public function getOwner(): ?int
	{
		$uid = $this->getStat()?->uid;

		return $uid !== null ? (int) $uid : null;
	}

	public function getGroup(): ?int
	{
		$gid = $this->getStat()?->gid;

		return $gid !== null ? (int) $gid : null;
	}

	public function getInode(): ?int
	{
		$ino = $this->getStat()?->ino;

		return $ino !== null ? (int) $ino : null;
	}

	public function getStat(): ?StatInfoInterface
	{
		return $this->entity()->getStat();
	}

	public function getLstat(): ?StatInfoInterface
	{
		return $this->entity()->getLstat();
	}

	public function getLinkTarget(): ?string
	{
		return $this->entity()->getLinkTarget();
	}

	public function getLinkInfo(): ?int
	{
		return $this->entity()->getLinkInfo();
	}
}
