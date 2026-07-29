<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class PayloadReader
{
	public static function read(
		Image $image,
		ClustersBlock $clusters,
		int $contentOffset,
		int $logicalSize,
	): string {
		return self::readRange($image, $clusters, $contentOffset, $logicalSize, 0, $logicalSize);
	}

	public static function readRange(
		Image $image,
		ClustersBlock $clusters,
		int $contentOffset,
		int $logicalSize,
		int $offset,
		int $length,
	): string {
		if ($logicalSize <= 0 || $length <= 0 || $offset >= $logicalSize) {
			return '';
		}
		$length = \min($length, $logicalSize - $offset);
		$skip = $offset;
		$cursor = $contentOffset;
		$result = '';

		while ($length > 0 && $cursor !== 0) {
			$page = PageLayout::read($image, $clusters, $cursor);
			$pageBytes = $page->contentSize;
			if ($skip >= $pageBytes) {
				$skip -= $pageBytes;
				$cursor = $page->nextOffset;
				continue;
			}
			$start = $page->contentOffset + $skip;
			$available = $pageBytes - $skip;
			$take = \min($length, $available);
			$result .= $image->read($start, $take);
			$length -= $take;
			$skip = 0;
			$cursor = $page->nextOffset;
		}

		return $result;
	}
}
