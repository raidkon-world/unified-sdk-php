<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class ResolvedEntry
{
	public function __construct(
		public string $internalPath,
		public int $type,
		public int $mode,
		public int $uid,
		public int $gid,
		public int $atime,
		public int $mtime,
		public int $ctime,
		public int $size,
		public int $contentOffset,
		public int $parentPageOffset,
		public int $childOffset,
		public ?string $symlinkTarget = null,
	) {
	}

	public function isDir(): bool
	{
		return $this->type === Constants::CHILD_TYPE_DIR;
	}

	public function isFile(): bool
	{
		return $this->type === Constants::CHILD_TYPE_FILE;
	}

	public function isSymlink(): bool
	{
		return $this->type === Constants::CHILD_TYPE_SYMLINK;
	}

	public static function root(int $rootPageOffset): self
	{
		$now = \time();

		return new self(
			internalPath: '',
			type: Constants::CHILD_TYPE_DIR,
			mode: 0o755,
			uid: 0,
			gid: 0,
			atime: $now,
			mtime: $now,
			ctime: $now,
			size: 0,
			contentOffset: $rootPageOffset,
			parentPageOffset: $rootPageOffset,
			childOffset: 0,
		);
	}

	public static function fromChild(string $internalPath, ChildRecord $child, int $parentPageOffset): self
	{
		return new self(
			internalPath: $internalPath,
			type: $child->type,
			mode: $child->mode,
			uid: $child->uid,
			gid: $child->gid,
			atime: $child->atime,
			mtime: $child->lastUpdateAt,
			ctime: $child->ctime,
			size: $child->size,
			contentOffset: $child->contentOffset,
			parentPageOffset: $parentPageOffset,
			childOffset: $child->offset,
		);
	}
}
