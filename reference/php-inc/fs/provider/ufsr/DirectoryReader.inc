<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class DirectoryHeader
{
	public function __construct(
		public string $parentPath,
		public int $endOffset,
		public int $childrenStart,
	) {
	}
}

final class DirectoryReader
{
	public static function readHeader(Image $image, ClustersBlock $clusters, int $parentPageOffset): DirectoryHeader
	{
		$page = PageLayout::read($image, $clusters, $parentPageOffset);
		$content = $image->read($page->contentOffset, $page->contentSize);
		$parentPathSize = Wire::u64le($content, 0);
		$parentPath = $parentPathSize > 0 ? \substr($content, 8, $parentPathSize) : '';
		$endOffset = Wire::u64le($content, 8 + $parentPathSize);
		$childrenStart = $page->contentOffset + 16 + $parentPathSize;

		return new DirectoryHeader($parentPath, $endOffset, $childrenStart);
	}

	/**
	 * @param callable(ChildRecord): void $consumer
	 */
	public static function eachChild(
		Image $image,
		ClustersBlock $clusters,
		int $parentPageOffset,
		callable $consumer,
	): void {
		$header = self::readHeader($image, $clusters, $parentPageOffset);
		$endOffset = $header->endOffset;
		$pageCursor = $parentPageOffset;
		$first = true;

		while ($pageCursor !== 0) {
			$page = PageLayout::read($image, $clusters, $pageCursor);
			$regionStart = $first ? $header->childrenStart : $page->contentOffset;
			$contentEnd = $page->contentOffset + $page->contentSize;
			$offset = $regionStart;

			while ($offset < $contentEnd && $offset < $endOffset) {
				if ($contentEnd - $offset < 37) {
					break;
				}
				try {
					$child = ChildRecord::read($image, $clusters, $offset);
				} catch (\RuntimeException) {
					break;
				}
				if ($child->name === '') {
					// Хвост страницы после последнего child chunk — не часть потока children.
					break;
				}
				$step = ChildRecord::sizeBytes($clusters, $child->type, $child->name);
				if ($step <= 0 || $offset + $step > $contentEnd) {
					break;
				}
				if (!$child->deleted) {
					$consumer($child);
				}
				$offset += $step;
			}

			$first = false;
			if ($page->nextOffset === 0 || $offset >= $endOffset) {
				break;
			}
			$pageCursor = $page->nextOffset;
		}
	}

	public static function findChild(
		Image $image,
		ClustersBlock $clusters,
		int $parentPageOffset,
		string $name,
	): ?ChildRecord {
		$found = null;
		self::eachChild($image, $clusters, $parentPageOffset, static function (ChildRecord $child) use ($name, &$found): void {
			if ($child->deleted) {
				return;
			}
			if ($child->name === $name) {
				$found = $child;
			}
		});

		return $found;
	}
}
