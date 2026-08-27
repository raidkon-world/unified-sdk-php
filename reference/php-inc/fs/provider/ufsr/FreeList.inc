<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class FreeRange
{
	public function __construct(
		public int $start,
		public int $end,
	) {
	}

	public function length(): int
	{
		return $this->end - $this->start;
	}
}

final class FreeRangeList
{
	/** @return list<FreeRange> */
	public static function read(Image $image, ClustersBlock $clusters, int $freeClusterOffset): array
	{
		$ranges = [];
		$cursor = $freeClusterOffset;
		while ($cursor !== 0) {
			$page = PageLayout::read($image, $clusters, $cursor);
			$content = $image->read($page->contentOffset, $page->contentSize);
			for ($i = 0; $i + Constants::FREE_RANGE_SIZE <= \strlen($content); $i += Constants::FREE_RANGE_SIZE) {
				$start = Wire::u64le($content, $i);
				$end = Wire::u64le($content, $i + 8);
				if ($start === 0 && $end === 0) {
					continue;
				}
				if ($start >= $end) {
					continue;
				}
				$ranges[] = new FreeRange($start, $end);
			}
			$cursor = $page->nextOffset;
		}

		return $ranges;
	}

	public static function write(Image $image, ClustersBlock $clusters, int $freeClusterOffset, array $ranges): void
	{
		$blob = '';
		foreach ($ranges as $range) {
			$blob .= Wire::packU64le($range->start) . Wire::packU64le($range->end);
		}
		$pageType = Constants::PAGE_TYPE_FILE;
		$clusterType = 0;
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$maxPages = (int) (\max(1, Constants::FREE_LIST_REGION_SIZE) / \max(1, $pageSize));
		$needPages = IndexBuckets::sequentialPageCount($clusters, $pageType, $clusterType, 0, \strlen($blob));
		if ($needPages > $maxPages) {
			throw new \RuntimeException('free list exceeds slot capacity');
		}
		IndexBuckets::writeChainSequential(
			$image,
			$clusters,
			$pageType,
			$clusterType,
			$freeClusterOffset,
			'',
			$blob,
		);
	}

	public static function append(Image $image, ClustersBlock $clusters, Superblock $superblock, string $type, FreeRange $range): void
	{
		$offset = $type === 'dir' ? $superblock->freeDirsClusterOffset : $superblock->freeFilesClusterOffset;
		$ranges = self::read($image, $clusters, $offset);
		$ranges[] = $range;
		self::write($image, $clusters, $offset, $ranges);
	}

	public static function totalFreeBytes(Image $image, ClustersBlock $clusters, Superblock $superblock): int
	{
		$total = 0;
		foreach (['dir', 'file'] as $type) {
			$offset = $type === 'dir' ? $superblock->freeDirsClusterOffset : $superblock->freeFilesClusterOffset;
			foreach (self::read($image, $clusters, $offset) as $range) {
				$total += $range->length();
			}
		}

		return $total;
	}
}

final class SidecarLocks
{
	public static function basePath(Image $image): string
	{
		return $image->path();
	}

	public static function direntLockPath(Image $image, int $parentOffset): string
	{
		return self::basePath($image) . '.dirent.' . $parentOffset . '.lock';
	}

	public static function freelistLockPath(Image $image, string $type, int $rangeStart): string
	{
		return self::basePath($image) . '.freelist.' . $type . '.' . $rangeStart . '.lock';
	}

	/**
	 * @return list<array{start:int,end:int}>
	 */
	public static function reservedPrefixes(Image $image, string $type): array
	{
		$pattern = self::basePath($image) . '.freelist.' . $type . '.*.lock';
		$reserved = [];
		foreach (\glob($pattern) ?: [] as $path) {
			if (!\preg_match('/\.freelist\.' . $type . '\.(\d+)\.lock$/', $path, $m)) {
				continue;
			}
			$start = (int) $m[1];
			$bytes = \is_file($path) ? @\file_get_contents($path) : false;
			$len = ($bytes !== false && \strlen($bytes) >= 8) ? Wire::u64le($bytes, 0) : 0;
			if ($len > 0) {
				$reserved[] = ['start' => $start, 'end' => $start + $len];
			}
		}

		return $reserved;
	}

	public static function overlapsReserved(int $start, int $length, array $reserved): bool
	{
		$end = $start + $length;
		foreach ($reserved as $item) {
			if ($start < $item['end'] && $end > $item['start']) {
				return true;
			}
		}

		return false;
	}

	public static function acquireDirentLock(Image $image, int $parentOffset, int $attempts = 40): bool
	{
		$path = self::direntLockPath($image, $parentOffset);
		for ($i = 0; $i < $attempts; $i++) {
			$fh = @\fopen($path, 'c+b');
			if ($fh === false) {
				\usleep(50_000);
				continue;
			}
			if (\flock($fh, LOCK_EX | LOCK_NB)) {
				\fclose($fh);

				return true;
			}
			\fclose($fh);
			\usleep((int) \min(50_000 * (2 ** $i), 2_000_000));
		}

		return false;
	}

	public static function releaseDirentLock(Image $image, int $parentOffset): void
	{
		$path = self::direntLockPath($image, $parentOffset);
		if (\is_file($path)) {
			@\unlink($path);
		}
	}

	public static function acquireFreelistLock(Image $image, string $type, int $rangeStart, int $reservedBytes, int $attempts = 40): bool
	{
		$path = self::freelistLockPath($image, $type, $rangeStart);
		for ($i = 0; $i < $attempts; $i++) {
			$fh = @\fopen($path, 'c+b');
			if ($fh === false) {
				\usleep(50_000);
				continue;
			}
			if (!\flock($fh, LOCK_EX | LOCK_NB)) {
				\fclose($fh);
				\usleep((int) \min(50_000 * (2 ** $i), 2_000_000));
				continue;
			}
			$size = \filesize($path) ?: 0;
			if ($size > 0) {
				\flock($fh, LOCK_UN);
				\fclose($fh);
				\usleep(50_000);
				continue;
			}
			\fwrite($fh, Wire::packU64le($reservedBytes));
			\fflush($fh);
			\flock($fh, LOCK_UN);
			\fclose($fh);

			return true;
		}

		return false;
	}

	public static function releaseFreelistLock(Image $image, string $type, int $rangeStart): void
	{
		$path = self::freelistLockPath($image, $type, $rangeStart);
		if (\is_file($path)) {
			@\unlink($path);
		}
	}

	public static function cleanupLocks(Image $image, ClustersBlock $clusters, Superblock $superblock): void
	{
		if (!$image->flock(LOCK_EX | LOCK_NB)) {
			return;
		}
		$base = self::basePath($image);
		foreach (\glob($base . '.freelist.*.lock') ?: [] as $path) {
			self::consumeFreelistLock($image, $clusters, $superblock, $path);
		}
		foreach (\glob($base . '.dirent.*.lock') ?: [] as $path) {
			@\unlink($path);
		}
		$image->flock(LOCK_UN);
	}

	private static function consumeFreelistLock(Image $image, ClustersBlock $clusters, Superblock $superblock, string $path): void
	{
		$fh = @\fopen($path, 'c+b');
		if ($fh === false || !\flock($fh, LOCK_EX | LOCK_NB)) {
			if (\is_resource($fh)) {
				\fclose($fh);
			}

			return;
		}
		if (!\preg_match('/\.freelist\.(dir|files)\.(\d+)\.lock$/', $path, $m)) {
			\flock($fh, LOCK_UN);
			\fclose($fh);

			return;
		}
		$type = $m[1] === 'dir' ? 'dir' : 'file';
		$start = (int) $m[2];
		$bytes = \stream_get_contents($fh);
		$reserved = \strlen($bytes) >= 8 ? Wire::u64le($bytes, 0) : 0;
		\flock($fh, LOCK_UN);
		\fclose($fh);
		if ($reserved <= 0) {
			@\unlink($path);

			return;
		}
		$listOffset = $type === 'dir' ? $superblock->freeDirsClusterOffset : $superblock->freeFilesClusterOffset;
		$ranges = FreeRangeList::read($image, $clusters, $listOffset);
		$newRanges = [];
		foreach ($ranges as $range) {
			if ($range->start === $start && $range->length() >= $reserved) {
				$newStart = $range->start + $reserved;
				if ($newStart < $range->end) {
					$newRanges[] = new FreeRange($newStart, $range->end);
				}
				continue;
			}
			$newRanges[] = $range;
		}
		FreeRangeList::write($image, $clusters, $listOffset, $newRanges);
		@\unlink($path);
	}
}

final class FreeListAllocator
{
	public static function allocate(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $type,
		int $needBytes,
	): int {
		for ($attempt = 0; $attempt < 40; $attempt++) {
			$superblock = Superblock::read($image);
			$rangeStart = self::tryAllocate($image, $clusters, $superblock, $type, $needBytes);
			if ($rangeStart !== null) {
				return $rangeStart;
			}
			self::growImage($image, $clusters, $superblock, $type, $needBytes);
		}

		throw new \RuntimeException('cannot allocate UFSR range');
	}

	private static function tryAllocate(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $type,
		int $needBytes,
	): ?int {
		$lockType = $type === 'dir' ? 'dir' : 'files';
		$listOffset = $type === 'dir' ? $superblock->freeDirsClusterOffset : $superblock->freeFilesClusterOffset;
		$reserved = SidecarLocks::reservedPrefixes($image, $lockType);
		foreach (FreeRangeList::read($image, $clusters, $listOffset) as $range) {
			if ($range->length() < $needBytes) {
				continue;
			}
			if (SidecarLocks::overlapsReserved($range->start, $needBytes, $reserved)) {
				continue;
			}
			if (!SidecarLocks::acquireFreelistLock($image, $lockType, $range->start, $needBytes)) {
				continue;
			}

			return $range->start;
		}

		return null;
	}

	public static function growImage(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $type,
		int $needBytes,
	): Superblock {
		for ($attempt = 0; $attempt < 40; $attempt++) {
			if ($image->flock(LOCK_EX | LOCK_NB)) {
				$current = Superblock::read($image);
				$oldSize = $current->size;
				$newSize = (int) \max(
					\ceil($oldSize * 1.3),
					$oldSize + $needBytes + 4096,
				);
				if ($newSize <= $oldSize) {
					$newSize = $oldSize + $needBytes + 4096;
				}
				$image->truncate($newSize);
				$updated = $current->withSize($newSize);
				$updated->write($image);
				FreeRangeList::append($image, $clusters, $updated, $type, new FreeRange($oldSize, $newSize));
				SidecarLocks::cleanupLocks($image, $clusters, $updated);
				$image->flock(LOCK_UN);
				$image->sync();

				return $updated;
			}
			\usleep((int) \min(50_000 * (2 ** $attempt), 2_000_000));
		}

		throw new \RuntimeException('cannot grow UFSR image');
	}

	/** @return list<FreeRange> */
	public static function pageChainRanges(
		Image $image,
		ClustersBlock $clusters,
		int $contentOffset,
		int $pages,
		int $pageType,
		int $clusterType,
	): array {
		$ranges = [];
		$cursor = $contentOffset;
		for ($i = 0; $i < $pages && $cursor !== 0; $i++) {
			$page = PageLayout::read($image, $clusters, $cursor);
			$ranges[] = new FreeRange($cursor, $cursor + $page->pageSizeBytes);
			$cursor = $page->nextOffset;
		}

		return $ranges;
	}

	public static function releaseChain(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $contentOffset,
		int $pages,
		int $pageType,
		int $clusterType,
	): void {
		$type = $pageType === Constants::PAGE_TYPE_DIR ? 'dir' : 'file';
		foreach (self::pageChainRanges($image, $clusters, $contentOffset, $pages, $pageType, $clusterType) as $range) {
			FreeRangeList::append($image, $clusters, $superblock, $type, $range);
		}
	}
}
