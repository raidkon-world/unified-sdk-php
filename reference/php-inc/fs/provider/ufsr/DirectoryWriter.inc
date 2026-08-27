<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class DirectoryWriter
{
	public static function endOffsetFieldAbs(Image $image, ClustersBlock $clusters, int $parentPageOffset): int
	{
		$header = DirectoryReader::readHeader($image, $clusters, $parentPageOffset);
		$page = PageLayout::read($image, $clusters, $parentPageOffset);
		$parentPathSize = \strlen($header->parentPath);

		return $page->contentOffset + 8 + $parentPathSize;
	}

	public static function reserveChild(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $parentPageOffset,
		int $childSize,
	): int {
		if (!SidecarLocks::acquireDirentLock($image, $parentPageOffset)) {
			throw new \RuntimeException('dirent lock failed');
		}
		try {
			$field = self::endOffsetFieldAbs($image, $clusters, $parentPageOffset);
			$endOffset = Wire::u64le($image->read($field, 8), 0);
			$childOffset = $endOffset;
			$newEnd = $endOffset + $childSize;
			self::ensureChildrenCapacity($image, $clusters, $superblock, $parentPageOffset, $newEnd);
			$image->write($field, Wire::packU64le($newEnd));

			return $childOffset;
		} finally {
			SidecarLocks::releaseDirentLock($image, $parentPageOffset);
		}
	}

	public static function ensureChildrenCapacity(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $parentPageOffset,
		int $requiredEndOffset,
	): void {
		while (self::childrenPhysicalEnd($image, $clusters, $parentPageOffset) < $requiredEndOffset) {
			$cursor = $parentPageOffset;
			$lastOffset = $parentPageOffset;
			while (true) {
				$page = PageLayout::read($image, $clusters, $cursor);
				$lastOffset = $cursor;
				if ($page->nextOffset === 0) {
					break;
				}
				$cursor = $page->nextOffset;
			}
			$lastPage = PageLayout::read($image, $clusters, $lastOffset);
			$newPageOffset = $lastOffset + $lastPage->pageSizeBytes;
			if ($newPageOffset + $lastPage->pageSizeBytes > $superblock->size) {
				FreeListAllocator::growImage($image, $clusters, $superblock, 'dir', $lastPage->pageSizeBytes);
				$superblock = Superblock::read($image);
			}
			$nextFieldOffset = $lastPage->isContinuation
				? $lastOffset + 9
				: $lastOffset + 1 + $clusters->dirTypeBytes();
			$image->write($nextFieldOffset, Wire::packU64le($newPageOffset));
			$continuation = PageLayout::encodeContinuationPage(
				$parentPageOffset,
				$clusters,
				Constants::PAGE_TYPE_DIR,
				$lastPage->clusterType,
				0,
				'',
			);
			$image->write($newPageOffset, $continuation);
		}
	}

	public static function childrenPhysicalEnd(Image $image, ClustersBlock $clusters, int $parentPageOffset): int
	{
		$cursor = $parentPageOffset;
		$end = 0;
		$first = true;
		while (true) {
			$page = PageLayout::read($image, $clusters, $cursor);
			if ($first) {
				$header = DirectoryReader::readHeader($image, $clusters, $cursor);
				$end = \max($end, $header->childrenStart);
				$first = false;
			}
			$end = \max($end, $page->contentOffset + $page->contentSize);
			if ($page->nextOffset === 0) {
				break;
			}
			$cursor = $page->nextOffset;
		}

		return $end;
	}

	public static function writeBytes(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $parentPageOffset,
		int $absoluteOffset,
		string $bytes,
	): void {
		self::ensureChildrenCapacity($image, $clusters, $superblock, $parentPageOffset, $absoluteOffset + \strlen($bytes));
		$cursor = $parentPageOffset;
		$first = true;
		$remaining = $bytes;
		$writeAt = $absoluteOffset;
		while ($remaining !== '') {
			$page = PageLayout::read($image, $clusters, $cursor);
			$regionStart = $first
				? DirectoryReader::readHeader($image, $clusters, $cursor)->childrenStart
				: $page->contentOffset;
			$regionEnd = $page->contentOffset + $page->contentSize;
			$first = false;
			if ($writeAt >= $regionEnd) {
				$cursor = $page->nextOffset;
				continue;
			}
			if ($writeAt < $regionStart) {
				$writeAt = $regionStart;
			}
			$take = \min(\strlen($remaining), $regionEnd - $writeAt);
			$image->write($writeAt, \substr($remaining, 0, $take));
			$remaining = \substr($remaining, $take);
			$writeAt += $take;
			if ($remaining === '') {
				break;
			}
			$cursor = $page->nextOffset;
		}
	}

	public static function listActiveChildNames(
		Image $image,
		ClustersBlock $clusters,
		int $dirPageOffset,
	): array {
		$names = [];
		DirectoryReader::eachChild($image, $clusters, $dirPageOffset, static function (ChildRecord $child) use (&$names): void {
			$names[] = $child->name;
		});

		return $names;
	}

	public static function parentPageForInternal(
		Image $image,
		Superblock $superblock,
		ClustersBlock $clusters,
		string $internalPath,
	): int {
		$parent = InternalPath::dirname($internalPath);
		if ($parent === '') {
			return $superblock->rootPageOffset;
		}
		$trusted = true;
		$entry = PathResolver::resolve($image, $superblock, $clusters, $parent, $trusted, false);
		if ($entry === null || !$entry->isDir()) {
			throw new \RuntimeException('parent directory missing');
		}

		return $entry->contentOffset;
	}
}
