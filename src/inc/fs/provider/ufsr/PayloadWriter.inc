<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class PayloadPlan
{
	/** @param list<int> $pageOffsets */
	public function __construct(
		public int $clusterType,
		public int $pageType,
		public int $pages,
		public int $totalBytes,
		public array $pageOffsets,
	) {
	}
}

final class PayloadWriter
{
	public static function planChain(
		ClustersBlock $clusters,
		int $pageType,
		int $dataLength,
	): array {
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);
		$listType = $pageType === Constants::PAGE_TYPE_DIR ? $clusters->dirSizesKib : $clusters->fileSizesKib;
		$clusterType = 0;
		foreach ($listType as $index => $kib) {
			$pageSize = $kib * 1024;
			if ($pageSize - $headerSize >= $dataLength) {
				$clusterType = $index;
				break;
			}
			$clusterType = $index;
		}
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$firstCap = $pageSize - $headerSize;
		$contCap = $pageSize - $contHeader;
		if ($dataLength <= $firstCap) {
			return ['cluster_type' => $clusterType, 'pages' => 1, 'need_bytes' => $pageSize];
		}
		$remaining = $dataLength - $firstCap;
		$extra = (int) \ceil($remaining / $contCap);

		return ['cluster_type' => $clusterType, 'pages' => 1 + $extra, 'need_bytes' => $pageSize * (1 + $extra)];
	}

	public static function allocateAndWrite(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $pageType,
		string $data,
		?int $excludeStart = null,
		?int $excludeEnd = null,
	): PayloadPlan {
		$plan = self::planChain($clusters, $pageType, \strlen($data));
		$clusterType = $plan['cluster_type'];
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$offsets = [];
		$cursor = 0;
		$dataLen = \strlen($data);
		for ($i = 0; $i < $plan['pages']; $i++) {
			$offsets[] = self::allocatePage(
				$image,
				$clusters,
				$superblock,
				$pageType === Constants::PAGE_TYPE_DIR ? 'dir' : 'file',
				$pageSize,
				$excludeStart,
				$excludeEnd,
			);
		}
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);
		$chainStart = $offsets[0];
		for ($i = 0; $i < $plan['pages']; $i++) {
			$offset = $offsets[$i];
			$next = $i + 1 < $plan['pages'] ? $offsets[$i + 1] : 0;
			if ($i === 0) {
				$chunk = \substr($data, 0, $pageSize - $headerSize);
				$page = PageLayout::encodeFirstPage($pageType, $clusterType, $clusters, $next, $chunk);
			} else {
				$chunk = \substr($data, $cursor, $pageSize - $contHeader);
				$page = PageLayout::encodeContinuationPage($chainStart, $clusters, $pageType, $clusterType, $next, $chunk);
			}
			$image->write($offset, $page);
			$cursor += \strlen($chunk);
		}

		return new PayloadPlan($clusterType, $pageType, $plan['pages'], $dataLen, $offsets);
	}

	private static function allocatePage(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $type,
		int $pageSize,
		?int $excludeStart,
		?int $excludeEnd,
	): int {
		for ($attempt = 0; $attempt < 8; $attempt++) {
			$offset = FreeListAllocator::allocate($image, $clusters, $superblock, $type, $pageSize);
			if ($excludeStart === null || $excludeEnd === null
				|| $offset + $pageSize <= $excludeStart
				|| $offset >= $excludeEnd) {
				return $offset;
			}
			$tail = $superblock->size;
			FreeListAllocator::growImage($image, $clusters, $superblock, $type, $pageSize);

			return $tail;
		}

		throw new \RuntimeException('cannot allocate payload outside directory children');
	}

	public static function canWriteInPlace(ResolvedEntry $entry, ClustersBlock $clusters, int $newSize): bool
	{
		if ($newSize > $entry->size) {
			return false;
		}
		$child = $entry;
		$pageSize = $clusters->pageSizeBytes(
			$child->isDir() ? Constants::PAGE_TYPE_DIR : ($child->isSymlink() ? Constants::PAGE_TYPE_SYMLINK : Constants::PAGE_TYPE_FILE),
			$child->type === Constants::CHILD_TYPE_DIR ? $clusters->dirSizesKib[0] : 0,
		);

		return $newSize <= $entry->size;
	}

	public static function writeInPlace(
		Image $image,
		ClustersBlock $clusters,
		ResolvedEntry $entry,
		string $data,
	): void {
		$child = ChildRecord::read($image, $clusters, $entry->childOffset);
		$cursor = $entry->contentOffset;
		$remaining = $data;
		while ($remaining !== '' && $cursor !== 0) {
			$page = PageLayout::read($image, $clusters, $cursor);
			$take = \min(\strlen($remaining), $page->contentSize);
			$chunk = \substr($remaining, 0, $take);
			$image->write($page->contentOffset, $chunk . \str_repeat("\0", $page->contentSize - \strlen($chunk)));
			$remaining = \substr($remaining, $take);
			$cursor = $page->nextOffset;
		}
		ChildRecord::patchPayloadMeta(
			$image,
			$clusters,
			$entry->childOffset,
			\strlen($data),
			$child->clusterType,
			$child->pages,
			$entry->contentOffset,
		);
	}

	public static function rewriteExisting(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		ResolvedEntry $entry,
		string $data,
	): PayloadPlan {
		$pageType = $entry->isDir()
			? Constants::PAGE_TYPE_DIR
			: ($entry->isSymlink() ? Constants::PAGE_TYPE_SYMLINK : Constants::PAGE_TYPE_FILE);
		$child = ChildRecord::read($image, $clusters, $entry->childOffset);
		$plan = self::planChain($clusters, $pageType, \strlen($data));
		if ($plan['pages'] === $child->pages && $plan['cluster_type'] === $child->clusterType) {
			self::writeInPlace($image, $clusters, $entry, $data);

			return new PayloadPlan($child->clusterType, $pageType, $child->pages, \strlen($data), [$entry->contentOffset]);
		}
		$pageSize = $clusters->pageSizeBytes($pageType, $child->clusterType);
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		if (\strlen($data) <= $pageSize - $headerSize && $plan['pages'] === 1 && $child->pages === 1) {
			self::writeInPlace($image, $clusters, $entry, $data);

			return new PayloadPlan($child->clusterType, $pageType, 1, \strlen($data), [$entry->contentOffset]);
		}
		FreeListAllocator::releaseChain(
			$image,
			$clusters,
			$superblock,
			$entry->contentOffset,
			$child->pages,
			$pageType,
			$child->clusterType,
		);
		$newPlan = self::allocateAndWrite($image, $clusters, $superblock, $pageType, $data);
		ChildRecord::patchPayloadMeta(
			$image,
			$clusters,
			$entry->childOffset,
			\strlen($data),
			$newPlan->clusterType,
			$newPlan->pages,
			$newPlan->pageOffsets[0],
		);

		return $newPlan;
	}
}
