<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class IndexWriter
{
	public static function allocateRecord(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $path,
	): int {
		$size = 40 + \strlen($path);

		return FreeListAllocator::allocate($image, $clusters, $superblock, 'file', $size);
	}

	public static function writeRecord(
		Image $image,
		int $recordOffset,
		string $path,
		int $seed,
		int $parentOffset,
		int $innerParentOffset,
		int $contentOffset,
	): void {
		$hash = PathHasher::hash($path, $seed);
		$bytes = Wire::packU64le($hash)
			. Wire::packU64le(\strlen($path))
			. $path
			. Wire::packU64le($parentOffset)
			. Wire::packU64le($innerParentOffset)
			. Wire::packU64le($contentOffset);
		$image->write($recordOffset, $bytes);
	}

	public static function insert(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $path,
		int $parentOffset,
		int $childOffset,
		int $contentOffset,
	): Superblock {
		if ($superblock->indexPageOffset === 0) {
			return $superblock;
		}
		$header = IndexReader::readHeader($image, $clusters, $superblock->indexPageOffset);
		$hash = PathHasher::hash($path, $header->pathHashSeed);
		$recordOffset = self::allocateRecord($image, $clusters, $superblock, $path);
		self::writeRecord($image, $recordOffset, $path, $header->pathHashSeed, $parentOffset, $childOffset - $parentOffset, $contentOffset);

		$buckets = IndexBuckets::readAll($image, $clusters, $superblock->indexPageOffset, $header->bucketCount);
		$buckets[] = ['hash' => $hash, 'record_offset' => $recordOffset];
		\usort($buckets, static fn (array $a, array $b): int => $a['hash'] <=> $b['hash']);

		return self::rewriteBuckets($image, $clusters, $superblock, $buckets);
	}

	public static function remove(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		string $path,
	): Superblock {
		if ($superblock->indexPageOffset === 0) {
			return $superblock;
		}
		$header = IndexReader::readHeader($image, $clusters, $superblock->indexPageOffset);
		$hash = PathHasher::hash($path, $header->pathHashSeed);
		$buckets = [];
		foreach (IndexBuckets::readAll($image, $clusters, $superblock->indexPageOffset, $header->bucketCount) as $bucket) {
			if ($bucket['hash'] !== $hash) {
				$buckets[] = $bucket;
			}
		}

		return self::rewriteBuckets($image, $clusters, $superblock, $buckets);
	}

	/**
	 * @param list<array{hash:int, record_offset:int}> $buckets
	 */
	private static function rewriteBuckets(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		array $buckets,
	): Superblock {
		$superblock = IndexBuckets::writeAll($image, $clusters, $superblock, $superblock->indexPageOffset, $buckets);
		$page = PageLayout::read($image, $clusters, $superblock->indexPageOffset);
		$image->write($page->contentOffset + 12, Wire::packU64le(\count($buckets)));
		if ($buckets === []) {
			$image->write($page->contentOffset + 20, Wire::packU64le(0));
			$image->write($page->contentOffset + 28, Wire::packU64le(0));

			return $superblock;
		}
		$image->write($page->contentOffset + 20, Wire::packU64le($buckets[0]['hash']));
		$image->write($page->contentOffset + 28, Wire::packU64le($buckets[\count($buckets) - 1]['hash']));

		return $superblock;
	}
}
