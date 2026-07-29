<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\StatInfo;
use raidkon\unified\fs\interfaces\StatInfoInterface;

final class EntityInfo implements EntityInfoInterface
{
	public function __construct(
		private readonly PathInterface $path,
		private readonly ResolvedEntry $entry,
		private readonly ?string $symlinkTarget,
		private readonly bool $writable,
	) {
	}

	public function getPath(): PathInterface
	{
		return $this->path;
	}

	public function exists(): bool
	{
		return true;
	}

	public function getType(): ?PathType
	{
		return match (true) {
			$this->entry->isDir() => PathType::Dir,
			$this->entry->isSymlink() => PathType::Link,
			$this->entry->isFile() => PathType::File,
			default => PathType::Unknown,
		};
	}

	public function isDir(): bool
	{
		return $this->entry->isDir();
	}

	public function isFile(): bool
	{
		return $this->entry->isFile();
	}

	public function isLink(): bool
	{
		return $this->entry->isSymlink();
	}

	public function isReadable(): bool
	{
		return true;
	}

	public function isWritable(): bool
	{
		return $this->writable;
	}

	public function isExecutable(): bool
	{
		return ($this->entry->mode & 0o111) !== 0;
	}

	public function getSize(): ?int
	{
		return $this->entry->isDir() ? 0 : $this->entry->size;
	}

	public function getPerms(): ?int
	{
		return $this->entry->mode & 0o7777;
	}

	public function getOwner(): ?int
	{
		return $this->entry->uid;
	}

	public function getGroup(): ?int
	{
		return $this->entry->gid;
	}

	public function getAccessTime(): ?int
	{
		return $this->entry->atime;
	}

	public function getModificationTime(): ?int
	{
		return $this->entry->mtime;
	}

	public function getMetadataChangeTime(): ?int
	{
		return $this->entry->ctime;
	}

	public function getInode(): ?int
	{
		return $this->entry->childOffset;
	}

	public function getLinkTarget(): ?string
	{
		return $this->symlinkTarget;
	}

	public function getLinkInfo(): ?int
	{
		return $this->entry->isSymlink() ? $this->entry->size : null;
	}

	public function getMimeContentType(): ?string
	{
		return null;
	}

	public function getStat(): ?StatInfoInterface
	{
		return $this->buildStat();
	}

	public function getLstat(): ?StatInfoInterface
	{
		return $this->buildStat();
	}

	private function buildStat(): StatInfo
	{
		$mode = $this->entry->mode;
		if ($this->entry->isDir()) {
			$mode |= 0o040000;
		} elseif ($this->entry->isSymlink()) {
			$mode |= 0o120000;
		} else {
			$mode |= 0o100000;
		}

		return new StatInfo(
			dev: 0,
			ino: $this->entry->childOffset,
			mode: $mode,
			nlink: 1,
			uid: $this->entry->uid,
			gid: $this->entry->gid,
			rdev: 0,
			size: $this->entry->size,
			atime: $this->entry->atime,
			mtime: $this->entry->mtime,
			ctime: $this->entry->ctime,
			blksize: 4096,
			blocks: (int) \ceil($this->entry->size / 512),
		);
	}
}
