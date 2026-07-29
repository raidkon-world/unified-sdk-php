<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class IndexHeader
{
	public function __construct(
		public int $typeIndex,
		public int $pathHashSeed,
		public int $bucketCount,
		public int $minHash,
		public int $maxHash,
		public int $bucketTableOffset,
	) {
	}
}

final readonly class IndexRecord
{
	public function __construct(
		public int $offset,
		public int $hash,
		public string $path,
		public int $parentOffset,
		public int $innerParentOffset,
		public int $contentOffset,
	) {
	}
}

final class IndexReader
{
	public static function readHeader(Image $image, ClustersBlock $clusters, int $indexPageOffset): IndexHeader
	{
		$page = PageLayout::read($image, $clusters, $indexPageOffset);
		$content = $image->read($page->contentOffset, \min($page->contentSize, Constants::INDEX_HEADER_SIZE));

		return new IndexHeader(
			typeIndex: Wire::u8($content, 0) & 0x0F,
			pathHashSeed: Wire::u64le($content, 4),
			bucketCount: Wire::u64le($content, 12),
			minHash: Wire::u64le($content, 20),
			maxHash: Wire::u64le($content, 28),
			bucketTableOffset: $page->contentOffset + Constants::INDEX_HEADER_SIZE,
		);
	}

	public static function findRecordOffset(
		Image $image,
		ClustersBlock $clusters,
		int $indexPageOffset,
		int $hash,
	): ?int {
		$header = self::readHeader($image, $clusters, $indexPageOffset);
		if ($header->typeIndex !== Constants::TYPE_INDEX_SORTED_HASH) {
			return null;
		}
		if ($hash < $header->minHash || $hash > $header->maxHash || $header->bucketCount === 0) {
			return null;
		}

		$low = 0;
		$high = $header->bucketCount - 1;
		while ($low <= $high) {
			$mid = intdiv($low + $high, 2);
			$bucket = IndexBuckets::readAt($image, $clusters, $indexPageOffset, $mid);
			$bucketHash = $bucket['hash'];
			if ($bucketHash === $hash) {
				return $bucket['record_offset'];
			}
			if ($bucketHash < $hash) {
				$low = $mid + 1;
			} else {
				$high = $mid - 1;
			}
		}

		return null;
	}

	public static function readRecord(Image $image, int $recordOffset): IndexRecord
	{
		$prefix = $image->read($recordOffset, 16);
		$hash = Wire::u64le($prefix, 0);
		$pathSize = Wire::u64le($prefix, 8);
		$full = $image->read($recordOffset, 40 + $pathSize);
		$path = \substr($full, 16, $pathSize);

		return new IndexRecord(
			offset: $recordOffset,
			hash: $hash,
			path: $path,
			parentOffset: Wire::u64le($full, 16 + $pathSize),
			innerParentOffset: Wire::u64le($full, 24 + $pathSize),
			contentOffset: Wire::u64le($full, 32 + $pathSize),
		);
	}
}
