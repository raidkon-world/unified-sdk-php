<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

/**
 * Таблица bucket[] индекса: заголовок только на первой странице, продолжение — по next_offset.
 * Байты таблицы адресуются линейно от bucketTableOffset; между страницами — заголовки continuation.
 */
final class IndexBuckets
{
	public static function firstRegionBytes(PageView $page): int
	{
		return $page->contentSize - Constants::INDEX_HEADER_SIZE;
	}

	public static function dataByteOffset(
		Image $image,
		ClustersBlock $clusters,
		int $indexPageOffset,
		int $dataByteOffset,
	): int {
		$cursor = $indexPageOffset;
		$first = true;
		while (true) {
			$page = PageLayout::read($image, $clusters, $cursor);
			$regionStart = $first ? $page->contentOffset + Constants::INDEX_HEADER_SIZE : $page->contentOffset;
			$regionBytes = $first ? self::firstRegionBytes($page) : $page->contentSize;
			$first = false;
			if ($dataByteOffset < $regionBytes) {
				return $regionStart + $dataByteOffset;
			}
			$dataByteOffset -= $regionBytes;
			if ($page->nextOffset === 0) {
				throw new \RuntimeException('index bucket offset out of range');
			}
			$cursor = $page->nextOffset;
		}
	}

	/** @return array{hash:int, record_offset:int} */
	public static function readAt(
		Image $image,
		ClustersBlock $clusters,
		int $indexPageOffset,
		int $bucketIndex,
	): array {
		$abs = self::dataByteOffset($image, $clusters, $indexPageOffset, $bucketIndex * Constants::BUCKET_SIZE);
		$raw = $image->read($abs, Constants::BUCKET_SIZE);

		return [
			'hash' => Wire::u64le($raw, 0),
			'record_offset' => Wire::u64le($raw, 8),
		];
	}

	/** @return list<array{hash:int, record_offset:int}> */
	public static function readAll(
		Image $image,
		ClustersBlock $clusters,
		int $indexPageOffset,
		int $count,
	): array {
		$out = [];
		for ($i = 0; $i < $count; $i++) {
			$out[] = self::readAt($image, $clusters, $indexPageOffset, $i);
		}

		return $out;
	}

	/**
	 * @param list<array{hash:int, record_offset:int}> $buckets
	 */
	public static function writeAll(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $indexPageOffset,
		array $buckets,
	): Superblock {
		$blob = '';
		foreach ($buckets as $bucket) {
			$blob .= Wire::packU64le($bucket['hash']) . Wire::packU64le($bucket['record_offset']);
		}

		return self::writeBlob($image, $clusters, $superblock, $indexPageOffset, $blob);
	}

	/**
	 * Pack-time: смежные страницы от $cursor.
	 *
	 * @return array{0:int,1:int} [chainStart, endCursor]
	 */
	public static function writeChainSequential(
		Image $image,
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		int $cursor,
		string $firstPagePrefix,
		string $blob,
	): array {
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);
		$firstCap = $pageSize - $headerSize - \strlen($firstPagePrefix);
		$contCap = $pageSize - $contHeader;
		$chunks = self::splitBlob($blob, $firstCap, $contCap);
		$offsets = [$cursor];
		for ($i = 1; $i < \count($chunks); $i++) {
			$offsets[] = $offsets[$i - 1] + $pageSize;
		}
		self::encodeChain($image, $clusters, $pageType, $clusterType, $offsets, $chunks, $firstPagePrefix);

		return [$cursor, $offsets[\count($offsets) - 1] + $pageSize];
	}

	/**
	 * Разбивка records по страницам (без разрезания записей). Элемент 0 — children на 1-й странице.
	 *
	 * @param list<string> $records
	 * @return list<string>
	 */
	public static function planRecordChunks(
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		string $firstPagePrefix,
		array $records,
	): array {
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);
		$firstCap = $pageSize - $headerSize - \strlen($firstPagePrefix);
		$contCap = $pageSize - $contHeader;
		$maxRecord = 0;
		foreach ($records as $record) {
			$len = \strlen($record);
			if ($len > $maxRecord) {
				$maxRecord = $len;
			}
		}
		if ($maxRecord > $contCap) {
			throw new \RuntimeException('directory child record exceeds page capacity');
		}

		/** @var list<string> $blobChunks */
		$blobChunks = [];
		$current = '';
		$capacity = $firstCap;
		foreach ($records as $record) {
			if ($record === '') {
				continue;
			}
			if (\strlen($current) + \strlen($record) > $capacity) {
				if ($current !== '') {
					$blobChunks[] = $current;
				}
				$current = $record;
				$capacity = $contCap;
				continue;
			}
			$current .= $record;
		}
		if ($current !== '') {
			$blobChunks[] = $current;
		}
		if ($blobChunks === []) {
			$blobChunks = [''];
		}

		return $blobChunks;
	}

	/**
	 * Абсолютный end_offset children после pack-time цепочки (с учётом заголовков continuation).
	 *
	 * @param list<string> $recordChunks
	 */
	public static function packedChainChildrenEndOffset(
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		int $pageOffset,
		int $firstPagePrefixLen,
		array $recordChunks,
	): int {
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		if ($recordChunks === [] || ($recordChunks === [''] && $recordChunks[0] === '')) {
			return $pageOffset + $headerSize + $firstPagePrefixLen;
		}

		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$lastIdx = \count($recordChunks) - 1;
		$lastChunk = $recordChunks[$lastIdx];
		if ($lastIdx === 0) {
			return $pageOffset + $headerSize + $firstPagePrefixLen + \strlen($lastChunk);
		}

		$lastPageOffset = $pageOffset + ($lastIdx * $pageSize);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);

		return $lastPageOffset + $contHeader + \strlen($lastChunk);
	}

	/**
	 * Pack-time: цепочка страниц, границы только между целыми $records (для children каталога).
	 *
	 * @param list<string> $records
	 * @return array{0:int,1:int} [chainStart, endCursor]
	 */
	public static function writeRecordChainSequential(
		Image $image,
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		int $cursor,
		string $firstPagePrefix,
		array $records,
	): array {
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$blobChunks = self::planRecordChunks($clusters, $pageType, $clusterType, $firstPagePrefix, $records);

		$offsets = [$cursor];
		for ($i = 1; $i < \count($blobChunks); $i++) {
			$offsets[] = $offsets[$i - 1] + $pageSize;
		}
		self::encodeChain($image, $clusters, $pageType, $clusterType, $offsets, $blobChunks, $firstPagePrefix);

		return [$cursor, $offsets[\count($offsets) - 1] + $pageSize];
	}

	public static function sequentialPageCount(
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		int $firstPagePrefixLen,
		int $blobLen,
	): int {
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);
		$firstCap = $pageSize - $headerSize - $firstPagePrefixLen;
		$contCap = $pageSize - $contHeader;
		$blob = $blobLen > 0 ? \str_repeat("\0", $blobLen) : '';

		return \count(self::splitBlob($blob, $firstCap, $contCap));
	}

	private static function writeBlob(
		Image $image,
		ClustersBlock $clusters,
		Superblock $superblock,
		int $indexPageOffset,
		string $bucketBlob,
	): Superblock {
		$firstPage = PageLayout::read($image, $clusters, $indexPageOffset);
		$headerPrefix = $image->read($firstPage->contentOffset, Constants::INDEX_HEADER_SIZE);
		$oldContinuations = self::collectContinuationOffsets($image, $clusters, $indexPageOffset);

		$pageType = Constants::PAGE_TYPE_FILE;
		$clusterType = $firstPage->clusterType;
		$pageSize = $firstPage->pageSizeBytes;
		$headerSize = PageLayout::headerSize($pageType, $clusters, false);
		$contHeader = PageLayout::headerSize($pageType, $clusters, true);
		$firstCap = $pageSize - $headerSize - Constants::INDEX_HEADER_SIZE;
		$contCap = $pageSize - $contHeader;
		$chunks = self::splitBlob($bucketBlob, $firstCap, $contCap);
		$needPages = \count($chunks);
		$havePages = 1 + \count($oldContinuations);

		$offsets = [$indexPageOffset];
		if ($needPages > $havePages) {
			for ($i = 1; $i < $havePages; $i++) {
				$offsets[] = $oldContinuations[$i - 1];
			}
			$lastOffset = $offsets[\count($offsets) - 1];
			$lastPage = PageLayout::read($image, $clusters, $lastOffset);
			$extra = $needPages - $havePages;
			for ($i = 0; $i < $extra; $i++) {
				$newPageOffset = $lastOffset + $lastPage->pageSizeBytes;
				if ($newPageOffset + $lastPage->pageSizeBytes > $superblock->size) {
					$superblock = FreeListAllocator::growImage($image, $clusters, $superblock, 'file', $lastPage->pageSizeBytes);
				}
				$offsets[] = $newPageOffset;
				$lastOffset = $newPageOffset;
			}
		} elseif ($needPages <= \count($oldContinuations)) {
			for ($i = 1; $i < $needPages; $i++) {
				$offsets[] = $oldContinuations[$i - 1];
			}
			for ($i = $needPages - 1; $i < \count($oldContinuations); $i++) {
				$off = $oldContinuations[$i];
				$page = PageLayout::read($image, $clusters, $off);
				FreeRangeList::append(
					$image,
					$clusters,
					$superblock,
					'file',
					new FreeRange($off, $off + $page->pageSizeBytes),
				);
			}
		} else {
			for ($i = 1; $i < $needPages; $i++) {
				$offsets[] = $oldContinuations[$i - 1];
			}
		}

		self::encodeChain($image, $clusters, $pageType, $clusterType, $offsets, $chunks, $headerPrefix);

		return $superblock;
	}

	/** @return list<int> */
	private static function collectContinuationOffsets(
		Image $image,
		ClustersBlock $clusters,
		int $indexPageOffset,
	): array {
		$out = [];
		$page = PageLayout::read($image, $clusters, $indexPageOffset);
		$cursor = $page->nextOffset;
		while ($cursor !== 0) {
			$out[] = $cursor;
			$cursor = PageLayout::read($image, $clusters, $cursor)->nextOffset;
		}

		return $out;
	}

	/** @return list<string> */
	private static function splitBlob(string $blob, int $firstCap, int $contCap): array
	{
		if ($blob === '') {
			return [''];
		}
		$chunks = [];
		$chunks[] = \substr($blob, 0, $firstCap);
		$rest = \substr($blob, \strlen($chunks[0]));
		while ($rest !== '') {
			$chunks[] = \substr($rest, 0, $contCap);
			$rest = \substr($rest, \strlen($chunks[\count($chunks) - 1]));
		}

		return $chunks;
	}

	/**
	 * @param list<int> $offsets
	 * @param list<string> $chunks
	 */
	private static function encodeChain(
		Image $image,
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		array $offsets,
		array $chunks,
		string $headerPrefix,
	): void {
		for ($i = 0; $i < \count($chunks); $i++) {
			$next = $i + 1 < \count($chunks) ? $offsets[$i + 1] : 0;
			if ($i === 0) {
				$content = $headerPrefix . $chunks[$i];
				$page = PageLayout::encodeFirstPage($pageType, $clusterType, $clusters, $next, $content);
			} else {
				$page = PageLayout::encodeContinuationPage(
					$offsets[0],
					$clusters,
					$pageType,
					$clusterType,
					$next,
					$chunks[$i],
				);
			}
			$image->write($offsets[$i], $page);
		}
	}
}
