<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class PageView
{
	public function __construct(
		public int $pageOffset,
		public int $pageType,
		public int $clusterType,
		public int $pageSizeBytes,
		public int $contentOffset,
		public int $contentSize,
		public int $nextOffset,
		public bool $isContinuation,
		public int $chainStartOffset,
	) {
	}
}

final class PageLayout
{
	public static function read(
		Image $image,
		ClustersBlock $clusters,
		int $pageOffset,
		?int $chainPageType = null,
		?int $chainClusterType = null,
	): PageView {
		$flags = Wire::u8($image->read($pageOffset, 1), 0);
		$continue = ($flags >> 2) & 1;
		if ($continue === 1) {
			$header = $image->read($pageOffset, 17);
			$chainStart = Wire::u64le($header, 1);
			$nextOffset = Wire::u64le($header, 9);
			$chain = self::read($image, $clusters, $chainStart);
			$contentOffset = $pageOffset + 17;
			$contentSize = $chain->pageSizeBytes - 17;

			return new PageView(
				pageOffset: $pageOffset,
				pageType: $chain->pageType,
				clusterType: $chain->clusterType,
				pageSizeBytes: $chain->pageSizeBytes,
				contentOffset: $contentOffset,
				contentSize: $contentSize,
				nextOffset: $nextOffset,
				isContinuation: true,
				chainStartOffset: $chainStart,
			);
		}

		$pageType = $flags & 3;
		$typeBytes = $pageType === Constants::PAGE_TYPE_DIR
			? $clusters->dirTypeBytes()
			: $clusters->fileTypeBytes();
		$headerSize = 1 + $typeBytes + 8;
		$header = $image->read($pageOffset, $headerSize);
		$clusterType = Wire::uLe($header, 1, $pageType === Constants::PAGE_TYPE_DIR ? $clusters->dunBits : $clusters->funBits);
		$nextOffset = Wire::u64le($header, 1 + $typeBytes);
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);

		return new PageView(
			pageOffset: $pageOffset,
			pageType: $pageType,
			clusterType: $clusterType,
			pageSizeBytes: $pageSize,
			contentOffset: $pageOffset + $headerSize,
			contentSize: $pageSize - $headerSize,
			nextOffset: $nextOffset,
			isContinuation: false,
			chainStartOffset: $pageOffset,
		);
	}

	public static function headerSize(int $pageType, ClustersBlock $clusters, bool $continuation): int
	{
		if ($continuation) {
			return 17;
		}
		$typeBytes = $pageType === Constants::PAGE_TYPE_DIR
			? $clusters->dirTypeBytes()
			: $clusters->fileTypeBytes();

		return 1 + $typeBytes + 8;
	}

	public static function encodeContinuationPage(
		int $chainStartOffset,
		ClustersBlock $clusters,
		int $pageType,
		int $clusterType,
		int $nextOffset,
		string $content,
	): string {
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$header = Wire::packU8(4)
			. Wire::packU64le($chainStartOffset)
			. Wire::packU64le($nextOffset);
		$pad = \str_repeat("\0", $pageSize - \strlen($header) - \strlen($content));

		return $header . $content . $pad;
	}

	public static function encodeFirstPage(
		int $pageType,
		int $clusterType,
		ClustersBlock $clusters,
		int $nextOffset,
		string $content,
	): string {
		$typeBytes = $pageType === Constants::PAGE_TYPE_DIR
			? $clusters->dirTypeBytes()
			: $clusters->fileTypeBytes();
		$pageSize = $clusters->pageSizeBytes($pageType, $clusterType);
		$header = Wire::packU8($pageType & 3)
			. Wire::packU($pageType === Constants::PAGE_TYPE_DIR ? $clusters->dunBits : $clusters->funBits, $clusterType)
			. Wire::packU64le($nextOffset);
		$padLen = $pageSize - \strlen($header) - \strlen($content);
		if ($padLen < 0) {
			throw new \RuntimeException('page content exceeds cluster capacity');
		}
		$pad = \str_repeat("\0", $padLen);

		return $header . $content . $pad;
	}
}
