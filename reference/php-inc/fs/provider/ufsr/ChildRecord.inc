<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class ChildRecord
{
	public function __construct(
		public int $offset,
		public int $type,
		public bool $deleted,
		public int $createAt,
		public int $lastUpdateAt,
		public int $atime,
		public int $ctime,
		public int $mode,
		public int $uid,
		public int $gid,
		public string $name,
		public int $size,
		public int $clusterType,
		public int $pages,
		public int $contentOffset,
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

	public static function read(Image $image, ClustersBlock $clusters, int $offset): self
	{
		$prefix = $image->read($offset, 37);
		$flags = Wire::u8($prefix, 0);
		$type = $flags & 3;
		$deleted = (($flags >> 2) & 1) === 1;
		$typeBytes = $type === Constants::CHILD_TYPE_DIR
			? $clusters->dirTypeBytes()
			: $clusters->fileTypeBytes();
		$totalPrefix = Constants::CHILD_FIXED_SIZE + $typeBytes;
		$bytes = $image->read($offset, $totalPrefix);
		$nameSize = Wire::u32le($bytes, 25);
		if ($nameSize > 4096) {
			throw new \RuntimeException('invalid child name size');
		}
		$full = $image->read($offset, $totalPrefix + $nameSize);
		$name = \substr($full, $totalPrefix, $nameSize);

		return new self(
			offset: $offset,
			type: $type,
			deleted: $deleted,
			createAt: Wire::u32le($bytes, 1),
			lastUpdateAt: Wire::u32le($bytes, 5),
			atime: Wire::u32le($bytes, 9),
			ctime: Wire::u32le($bytes, 13),
			mode: Wire::u32le($bytes, 17),
			uid: Wire::u16le($bytes, 21),
			gid: Wire::u16le($bytes, 23),
			name: $name,
			size: Wire::u64le($bytes, 29),
			clusterType: Wire::uLe($bytes, 37, $type === Constants::CHILD_TYPE_DIR ? $clusters->dunBits : $clusters->funBits),
			pages: Wire::u16le($bytes, 37 + $typeBytes),
			contentOffset: Wire::u64le($bytes, 39 + $typeBytes),
		);
	}

	public static function sizeBytes(ClustersBlock $clusters, int $type, string $name): int
	{
		$typeBytes = $type === Constants::CHILD_TYPE_DIR
			? $clusters->dirTypeBytes()
			: $clusters->fileTypeBytes();

		return Constants::CHILD_FIXED_SIZE + $typeBytes + \strlen($name);
	}

	public static function encode(
		ClustersBlock $clusters,
		int $type,
		int $mode,
		int $uid,
		int $gid,
		string $name,
		int $size,
		int $clusterType,
		int $pages,
		int $contentOffset,
		?int $now = null,
	): string {
		$now ??= \time();
		$typeBytes = $type === Constants::CHILD_TYPE_DIR
			? $clusters->dirTypeBytes()
			: $clusters->fileTypeBytes();
		$flags = $type & 3;

		return Wire::packU8($flags)
			. Wire::packU32le($now)
			. Wire::packU32le($now)
			. Wire::packU32le($now)
			. Wire::packU32le($now)
			. Wire::packU32le($mode)
			. Wire::packU16le($uid)
			. Wire::packU16le($gid)
			. Wire::packU32le(\strlen($name))
			. Wire::packU64le($size)
			. Wire::packU($type === Constants::CHILD_TYPE_DIR ? $clusters->dunBits : $clusters->funBits, $clusterType)
			. Wire::packU16le($pages)
			. Wire::packU64le($contentOffset)
			. $name;
	}

	public static function encodeState(
		ClustersBlock $clusters,
		ChildRecord $child,
		bool $deleted = false,
	): string {
		$flags = ($child->type & 3) | ($deleted ? 4 : 0);

		return Wire::packU8($flags)
			. Wire::packU32le($child->createAt)
			. Wire::packU32le($child->lastUpdateAt)
			. Wire::packU32le($child->atime)
			. Wire::packU32le($child->ctime)
			. Wire::packU32le($child->mode)
			. Wire::packU16le($child->uid)
			. Wire::packU16le($child->gid)
			. Wire::packU32le(\strlen($child->name))
			. Wire::packU64le($child->size)
			. Wire::packU($child->type === Constants::CHILD_TYPE_DIR ? $clusters->dunBits : $clusters->funBits, $child->clusterType)
			. Wire::packU16le($child->pages)
			. Wire::packU64le($child->contentOffset)
			. $child->name;
	}

	public static function patchDeleted(Image $image, int $offset, bool $deleted): void
	{
		$flags = Wire::u8($image->read($offset, 1), 0);
		$flags = $deleted ? ($flags | 4) : ($flags & ~4);
		$image->write($offset, Wire::packU8($flags));
	}

	public static function patchTimes(Image $image, int $offset, ?int $mtime = null, ?int $atime = null, ?int $ctime = null): void
	{
		if ($mtime !== null) {
			$image->write($offset + 5, Wire::packU32le($mtime));
		}
		if ($atime !== null) {
			$image->write($offset + 9, Wire::packU32le($atime));
		}
		if ($ctime !== null) {
			$image->write($offset + 13, Wire::packU32le($ctime));
		}
	}

	public static function patchModeOwner(Image $image, int $offset, ?int $mode = null, ?int $uid = null, ?int $gid = null): void
	{
		if ($mode !== null) {
			$image->write($offset + 17, Wire::packU32le($mode));
		}
		if ($uid !== null) {
			$image->write($offset + 21, Wire::packU16le($uid));
		}
		if ($gid !== null) {
			$image->write($offset + 23, Wire::packU16le($gid));
		}
	}

	public static function patchPayloadMeta(
		Image $image,
		ClustersBlock $clusters,
		int $offset,
		int $size,
		int $clusterType,
		int $pages,
		int $contentOffset,
	): void {
		$child = self::read($image, $clusters, $offset);
		$updated = new self(
			offset: $child->offset,
			type: $child->type,
			deleted: $child->deleted,
			createAt: $child->createAt,
			lastUpdateAt: \time(),
			atime: $child->atime,
			ctime: \time(),
			mode: $child->mode,
			uid: $child->uid,
			gid: $child->gid,
			name: $child->name,
			size: $size,
			clusterType: $clusterType,
			pages: $pages,
			contentOffset: $contentOffset,
		);
		$image->write($offset, self::encodeState($clusters, $updated, $child->deleted));
	}
}
