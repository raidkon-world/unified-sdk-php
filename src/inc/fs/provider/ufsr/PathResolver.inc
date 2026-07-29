<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class PathResolver
{
	public static function resolve(
		Image $image,
		Superblock $superblock,
		ClustersBlock $clusters,
		string $internalPath,
		bool &$indexTrusted,
		bool $allowWrite,
	): ?ResolvedEntry {
		$internalPath = InternalPath::norm($internalPath);
		if ($internalPath === '') {
			return ResolvedEntry::root($superblock->rootPageOffset);
		}

		if ($indexTrusted && $superblock->indexPageOffset !== 0) {
			$viaIndex = self::resolveViaIndex($image, $superblock, $clusters, $internalPath);
			if ($viaIndex !== null) {
				$entry = self::hydrateFromChild($image, $clusters, $viaIndex);
				if ($entry !== null) {
					return $entry;
				}
			} else {
				self::invalidateIndex($image, $superblock, $indexTrusted, $allowWrite);
			}
		}

		return self::resolveViaTree($image, $superblock, $clusters, $internalPath);
	}

	private static function resolveViaIndex(
		Image $image,
		Superblock $superblock,
		ClustersBlock $clusters,
		string $internalPath,
	): ?IndexRecord {
		$header = IndexReader::readHeader($image, $clusters, $superblock->indexPageOffset);
		$hash = PathHasher::hash($internalPath, $header->pathHashSeed);
		$recordOffset = IndexReader::findRecordOffset($image, $clusters, $superblock->indexPageOffset, $hash);
		if ($recordOffset === null) {
			return null;
		}
		$record = IndexReader::readRecord($image, $recordOffset);
		if ($record->path !== $internalPath || $record->hash !== $hash) {
			return null;
		}

		return $record;
	}

	private static function hydrateFromChild(
		Image $image,
		ClustersBlock $clusters,
		IndexRecord $record,
	): ?ResolvedEntry {
		$childOffset = $record->parentOffset + $record->innerParentOffset;
		$child = ChildRecord::read($image, $clusters, $childOffset);
		if ($child->deleted || $child->name !== InternalPath::basename($record->path)) {
			return null;
		}

		return ResolvedEntry::fromChild($record->path, $child, $record->parentOffset);
	}

	private static function resolveViaTree(
		Image $image,
		Superblock $superblock,
		ClustersBlock $clusters,
		string $internalPath,
	): ?ResolvedEntry {
		$segments = InternalPath::segments($internalPath);
		$dirOffset = $superblock->rootPageOffset;
		$currentPath = '';

		foreach ($segments as $index => $segment) {
			$child = DirectoryReader::findChild($image, $clusters, $dirOffset, $segment);
			if ($child === null || $child->deleted) {
				return null;
			}
			$currentPath = InternalPath::join($currentPath, $segment);
			$isLast = $index === \count($segments) - 1;
			if ($isLast) {
				return ResolvedEntry::fromChild($currentPath, $child, $dirOffset);
			}
			if (!$child->isDir()) {
				return null;
			}
			$dirOffset = $child->contentOffset;
		}

		return null;
	}

	private static function invalidateIndex(
		Image $image,
		Superblock $superblock,
		bool &$indexTrusted,
		bool $allowWrite,
	): void {
		$indexTrusted = false;
		if ($allowWrite && $superblock->indexPageOffset !== 0) {
			$updated = $superblock->withIndexPageOffset(0);
			$updated->write($image);
		}
	}
}
