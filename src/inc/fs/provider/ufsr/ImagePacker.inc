<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

use raidkon\unified\fs\interfaces\RegistryEntryInterface;
use raidkon\unified\fs\interfaces\RegistryFilesInterface;

/**
 * Одноразовая сборка образа UFSR 0.0.1 при initRegistryFiles.
 * Дерево планируется только на время pack; в runtime UfsrFs ничего не кэширует.
 */
final class ImagePacker
{
	/** @var array<string, array{dir:bool,mode:int,uid:int,gid:int,size:int,data:string}> */
	private array $nodes = [];

	public function __construct(
		private readonly Image $image,
		private readonly ClustersBlock $clusters,
		private int $pathHashSeed,
	) {
	}

	public static function pack(Image $image, RegistryFilesInterface $registry): Superblock
	{
		$clusters = ClustersBlock::fromString(Constants::DEFAULT_CLUSTERS);
		$seedParts = \unpack('V2', \random_bytes(8));
		$packer = new self($image, $clusters, ($seedParts[2] << 32) | $seedParts[1]);
		$packer->ingest($registry);
		$packer->writeImage();

		return Superblock::read($image);
	}

	private function ingest(RegistryFilesInterface $registry): void
	{
		$this->nodes[''] = [
			'dir' => true,
			'mode' => 0o755,
			'uid' => 0,
			'gid' => 0,
			'size' => 0,
			'data' => '',
		];

		$entries = $registry->all();
		\usort($entries, static function (RegistryEntryInterface $a, RegistryEntryInterface $b): int {
			$da = InternalPath::depth($a->getPath());
			$db = InternalPath::depth($b->getPath());
			if ($da !== $db) {
				return $da <=> $db;
			}
			if ($a->isDir() !== $b->isDir()) {
				return $a->isDir() ? -1 : 1;
			}

			return $a->getPath() <=> $b->getPath();
		});

		foreach ($entries as $entry) {
			$path = InternalPath::norm($entry->getPath());
			if ($path === '') {
				continue;
			}
			self::ensureParentDirs($this->nodes, $path);
			$this->nodes[$path] = [
				'dir' => $entry->isDir(),
				'mode' => $entry->getMode(),
				'uid' => $entry->getUid(),
				'gid' => $entry->getGid(),
				'size' => $entry->isDir() ? 0 : $entry->getSizeBytes(),
				'data' => '',
			];
		}
	}

	/** @param array<string, array{dir:bool,mode:int,uid:int,gid:int,size:int,data:string}> $nodes */
	private static function ensureParentDirs(array &$nodes, string $path): void
	{
		$parent = InternalPath::dirname($path);
		if ($parent !== '' && !isset($nodes[$parent])) {
			self::ensureParentDirs($nodes, $parent);
			$nodes[$parent] = [
				'dir' => true,
				'mode' => 0o755,
				'uid' => 0,
				'gid' => 0,
				'size' => 0,
				'data' => '',
			];
		}
	}

	private function writeImage(): void
	{
		$clustersRaw = $this->clusters->serialize();
		$clustersLen = \strlen($clustersRaw);
		$freeDirs = Constants::CLUSTERS_OFFSET + $clustersLen;
		$freeFiles = $freeDirs + Constants::FREE_LIST_REGION_SIZE;
		$dataStart = $freeFiles + Constants::FREE_LIST_REGION_SIZE;

		/** @var array<string, int> $pageOffsets */
		$pageOffsets = [];
		$cursor = $dataStart;

		foreach ($this->sortedPaths() as $path) {
			$node = $this->nodes[$path];
			if ($node['dir']) {
				[$pageOffset, $cursor] = $this->writeDirectoryPage($path, $cursor);
				$pageOffsets[$path] = $pageOffset;
				continue;
			}
			[$pageOffset, $cursor, $pages, $clusterType] = $this->writeFilePages($path, $cursor);
			$pageOffsets[$path] = $pageOffset;
			$this->nodes[$path]['pages'] = $pages;
			$this->nodes[$path]['clusterType'] = $clusterType;
		}

		foreach ($this->sortedPaths() as $path) {
			if (!$this->nodes[$path]['dir']) {
				continue;
			}
			$this->rewriteDirectoryChildren($path, $pageOffsets);
		}

		$indexPaths = \array_values(\array_filter(
			\array_keys($this->nodes),
			static fn (string $p): bool => $p !== '',
		));
		[$indexPageOffset, $recordOffsets, $cursor] = $this->writeIndex($indexPaths, $pageOffsets, $cursor);
		foreach ($recordOffsets as $path => $recordOffset) {
			$this->writeIndexRecord($recordOffset, $path, $pageOffsets);
		}

		$finalSize = $cursor;
		$this->writeFreeListSlots($freeDirs, $freeFiles);
		$superblock = new Superblock(
			rootPageOffset: $pageOffsets[''],
			indexPageOffset: $indexPageOffset,
			clustersLength: $clustersLen,
			freeDirsClusterOffset: $freeDirs,
			freeFilesClusterOffset: $freeFiles,
			size: $finalSize,
		);
		$this->image->write(Constants::CLUSTERS_OFFSET, $clustersRaw);
		$superblock->write($this->image);
		$this->image->truncate($finalSize);
		$this->image->sync();
	}

	/**
	 * @return array{0:int,1:int} [pageOffset, endCursor]
	 */
	private function writeDirectoryPage(string $dirPath, int $cursor): array
	{
		$childRecords = $this->placeholderChildRecords($dirPath);
		$maxChildBytes = 0;
		foreach ($childRecords as $encoded) {
			$maxChildBytes = \max($maxChildBytes, \strlen($encoded));
		}
		$parentPathBytes = $dirPath;
		$headerSize = PageLayout::headerSize(Constants::PAGE_TYPE_DIR, $this->clusters, false);
		$dirHeaderSize = 16 + \strlen($parentPathBytes);
		$clusterType = $this->pickDirClusterForChildren($dirHeaderSize, $maxChildBytes, $childRecords);
		$dirPrefixPlaceholder = Wire::packU64le(\strlen($parentPathBytes))
			. $parentPathBytes
			. Wire::packU64le(0);
		$chunks = IndexBuckets::planRecordChunks(
			$this->clusters,
			Constants::PAGE_TYPE_DIR,
			$clusterType,
			$dirPrefixPlaceholder,
			$childRecords,
		);
		$endOffset = IndexBuckets::packedChainChildrenEndOffset(
			$this->clusters,
			Constants::PAGE_TYPE_DIR,
			$clusterType,
			$cursor,
			\strlen($dirPrefixPlaceholder),
			$chunks,
		);
		$dirPrefix = Wire::packU64le(\strlen($parentPathBytes))
			. $parentPathBytes
			. Wire::packU64le($endOffset);

		return IndexBuckets::writeRecordChainSequential(
			$this->image,
			$this->clusters,
			Constants::PAGE_TYPE_DIR,
			$clusterType,
			$cursor,
			$dirPrefix,
			$childRecords,
		);
	}

	/** @return list<string> */
	private function placeholderChildRecords(string $dirPath): array
	{
		$childRecords = [];
		foreach ($this->directChildren($dirPath) as $childPath) {
			$childNode = $this->nodes[$childPath];
			$childName = InternalPath::basename($childPath);
			$childType = $childNode['dir'] ? Constants::CHILD_TYPE_DIR : Constants::CHILD_TYPE_FILE;
			$childRecords[] = ChildRecord::encode(
				$this->clusters,
				$childType,
				$childNode['mode'],
				$childNode['uid'],
				$childNode['gid'],
				$childName,
				$childNode['size'],
				0,
				1,
				0,
			);
		}

		return $childRecords;
	}

	private function pickDirClusterForChildren(int $dirHeaderSize, int $maxChildBytes, array $childRecords): int
	{
		$totalChildren = \array_sum(\array_map('\strlen', $childRecords));
		$headerSize = PageLayout::headerSize(Constants::PAGE_TYPE_DIR, $this->clusters, false);
		$contHeader = PageLayout::headerSize(Constants::PAGE_TYPE_DIR, $this->clusters, true);
		$last = \count($this->clusters->dirSizesKib) - 1;
		for ($index = 0; $index <= $last; $index++) {
			$pageSize = $this->clusters->pageSizeBytes(Constants::PAGE_TYPE_DIR, $index);
			$firstCap = $pageSize - $headerSize - $dirHeaderSize;
			$contCap = $pageSize - $contHeader;
			if ($maxChildBytes <= $contCap && ($firstCap >= $maxChildBytes || $totalChildren === 0)) {
				return $index;
			}
		}

		throw new \RuntimeException('directory children exceed cluster capacity: max child ' . $maxChildBytes);
	}

	/**
	 * @return array{0:int,1:int,2:int,3:int} [pageOffset, endCursor, pages, clusterType]
	 */
	private function writeFilePages(string $path, int $cursor): array
	{
		$node = $this->nodes[$path];
		$plan = PayloadWriter::planChain($this->clusters, Constants::PAGE_TYPE_FILE, $node['size']);
		$pageType = Constants::PAGE_TYPE_FILE;
		$clusterType = $plan['cluster_type'];
		$pageSize = $this->clusters->pageSizeBytes($pageType, $clusterType);
		$pages = $plan['pages'];
		$offsets = [];
		for ($i = 0; $i < $pages; $i++) {
			$offsets[] = $cursor + ($i * $pageSize);
		}
		$chainStart = $offsets[0];
		for ($i = 0; $i < $pages; $i++) {
			$next = $i + 1 < $pages ? $offsets[$i + 1] : 0;
			if ($i === 0) {
				$page = PageLayout::encodeFirstPage($pageType, $clusterType, $this->clusters, $next, '');
			} else {
				$page = PageLayout::encodeContinuationPage($chainStart, $this->clusters, $pageType, $clusterType, $next, '');
			}
			$this->image->write($offsets[$i], $page);
		}

		return [$offsets[0], $cursor + ($pages * $pageSize), $pages, $clusterType];
	}

	/** @param array<string, int> $pageOffsets */
	private function rewriteDirectoryChildren(string $dirPath, array $pageOffsets): void
	{
		$pageOffset = $pageOffsets[$dirPath];
		$header = DirectoryReader::readHeader($this->image, $this->clusters, $pageOffset);
		$firstPage = PageLayout::read($this->image, $this->clusters, $pageOffset);
		$childRecords = $this->placeholderChildRecords($dirPath);
		$dirPrefix = Wire::packU64le(\strlen($header->parentPath))
			. $header->parentPath
			. Wire::packU64le($header->endOffset);
		$chunks = IndexBuckets::planRecordChunks(
			$this->clusters,
			Constants::PAGE_TYPE_DIR,
			$firstPage->clusterType,
			$dirPrefix,
			$childRecords,
		);
		$children = $this->directChildren($dirPath);
		$childIndex = 0;
		$pageCursor = $pageOffset;
		$chunkIndex = 0;

		while ($pageCursor !== 0 && $childIndex < \count($children)) {
			$page = PageLayout::read($this->image, $this->clusters, $pageCursor);
			$regionStart = $chunkIndex === 0 ? $header->childrenStart : $page->contentOffset;
			$chunkLen = \strlen($chunks[$chunkIndex] ?? '');
			$regionEnd = $regionStart + $chunkLen;
			$offset = $regionStart;

			while ($offset < $regionEnd && $childIndex < \count($children)) {
				$childPath = $children[$childIndex];
				$childNode = $this->nodes[$childPath];
				$child = ChildRecord::read($this->image, $this->clusters, $offset);
				$pages = 1;
				$clusterType = 0;
				if ($childNode['dir']) {
					$dirHeaderSize = 16 + \strlen($childPath);
					$clusterType = $this->clusters->pickDirCluster(
						$dirHeaderSize,
						PageLayout::headerSize(Constants::PAGE_TYPE_DIR, $this->clusters, false),
					);
				} else {
					$filePlan = PayloadWriter::planChain($this->clusters, Constants::PAGE_TYPE_FILE, $childNode['size']);
					$pages = $filePlan['pages'];
					$clusterType = $filePlan['cluster_type'];
				}
				$encoded = ChildRecord::encode(
					$this->clusters,
					$child->type,
					$child->mode,
					$child->uid,
					$child->gid,
					$child->name,
					$child->size,
					$clusterType,
					$pages,
					$pageOffsets[$childPath],
				);
				$this->image->write($offset, $encoded);
				$offset += \strlen($encoded);
				$childIndex++;
			}

			if ($childIndex >= \count($children)) {
				break;
			}
			if ($page->nextOffset === 0) {
				throw new \RuntimeException(
					'directory child does not fit during pack rewrite: ' . $children[$childIndex],
				);
			}
			$pageCursor = $page->nextOffset;
			$chunkIndex++;
		}

		if ($childIndex < \count($children)) {
			throw new \RuntimeException('directory children incomplete during pack rewrite: ' . $dirPath);
		}
	}

	/**
	 * @param list<string> $paths
	 * @param array<string, int> $pageOffsets
	 * @return array{0:int,1:array<string,int>,2:int}
	 */
	private function writeIndex(array $paths, array $pageOffsets, int $cursor): array
	{
		$buckets = [];
		foreach ($paths as $path) {
			$buckets[] = ['hash' => PathHasher::hash($path, $this->pathHashSeed), 'path' => $path];
		}
		\usort($buckets, static fn (array $a, array $b): int => $a['hash'] <=> $b['hash']);

		$indexPageOffset = $cursor;
		$clusterType = $this->clusters->pickFileCluster(
			Constants::INDEX_HEADER_SIZE + (\count($buckets) * Constants::BUCKET_SIZE),
			PageLayout::headerSize(Constants::PAGE_TYPE_FILE, $this->clusters, false),
		);
		$indexPageSize = $this->clusters->pageSizeBytes(Constants::PAGE_TYPE_FILE, $clusterType);
		$indexPages = IndexBuckets::sequentialPageCount(
			$this->clusters,
			Constants::PAGE_TYPE_FILE,
			$clusterType,
			Constants::INDEX_HEADER_SIZE,
			\count($buckets) * Constants::BUCKET_SIZE,
		);
		$recordCursor = $indexPageOffset + ($indexPages * $indexPageSize);
		/** @var array<string, int> $recordOffsets */
		$recordOffsets = [];
		foreach ($buckets as $bucket) {
			$recordOffsets[$bucket['path']] = $recordCursor;
			$recordCursor += 40 + \strlen($bucket['path']);
		}

		$minHash = $buckets === [] ? 0 : $buckets[0]['hash'];
		$maxHash = $buckets === [] ? 0 : $buckets[\count($buckets) - 1]['hash'];
		$indexHeader = Wire::packU8(Constants::TYPE_INDEX_SORTED_HASH)
			. "\0\0\0"
			. Wire::packU64le($this->pathHashSeed)
			. Wire::packU64le(\count($buckets))
			. Wire::packU64le($minHash)
			. Wire::packU64le($maxHash);
		$bucketBlob = '';
		foreach ($buckets as $bucket) {
			$bucketBlob .= Wire::packU64le($bucket['hash']) . Wire::packU64le($recordOffsets[$bucket['path']]);
		}
		IndexBuckets::writeChainSequential(
			$this->image,
			$this->clusters,
			Constants::PAGE_TYPE_FILE,
			$clusterType,
			$indexPageOffset,
			$indexHeader,
			$bucketBlob,
		);
		$recordEnd = $recordCursor;

		return [$indexPageOffset, $recordOffsets, $recordEnd];
	}

	/** @param array<string, int> $pageOffsets */
	private function writeIndexRecord(int $recordOffset, string $path, array $pageOffsets): void
	{
		$parent = InternalPath::dirname($path);
		$parentOffset = $pageOffsets[$parent];
		$child = DirectoryReader::findChild($this->image, $this->clusters, $parentOffset, InternalPath::basename($path));
		if ($child === null) {
			throw new \RuntimeException('packed child missing for index record: ' . $path);
		}
		$bytes = Wire::packU64le(PathHasher::hash($path, $this->pathHashSeed))
			. Wire::packU64le(\strlen($path))
			. $path
			. Wire::packU64le($parentOffset)
			. Wire::packU64le($child->offset - $parentOffset)
			. Wire::packU64le($pageOffsets[$path]);
		$this->image->write($recordOffset, $bytes);
	}

	private function writeFreeListSlots(int $freeDirs, int $freeFiles): void
	{
		$dirPage = PageLayout::encodeFirstPage(Constants::PAGE_TYPE_FILE, 0, $this->clusters, 0, '');
		$filePage = PageLayout::encodeFirstPage(Constants::PAGE_TYPE_FILE, 0, $this->clusters, 0, '');
		$this->image->write($freeDirs, $dirPage . \str_repeat("\0", Constants::FREE_LIST_REGION_SIZE - \strlen($dirPage)));
		$this->image->write($freeFiles, $filePage . \str_repeat("\0", Constants::FREE_LIST_REGION_SIZE - \strlen($filePage)));
	}

	/** @return list<string> */
	private function sortedPaths(): array
	{
		$paths = \array_keys($this->nodes);
		\usort($paths, static function (string $a, string $b): int {
			$da = InternalPath::depth($a);
			$db = InternalPath::depth($b);
			if ($da !== $db) {
				return $da <=> $db;
			}

			return $a <=> $b;
		});

		return $paths;
	}

	/** @return list<string> */
	private function directChildren(string $dirPath): array
	{
		$prefix = $dirPath === '' ? '' : $dirPath . '/';
		$children = [];
		foreach (\array_keys($this->nodes) as $path) {
			if ($path === $dirPath) {
				continue;
			}
			if ($dirPath === '') {
				if (!\str_contains($path, '/')) {
					$children[] = $path;
				}
				continue;
			}
			if (\str_starts_with($path, $prefix) && !\str_contains(\substr($path, \strlen($prefix)), '/')) {
				$children[] = $path;
			}
		}
		\sort($children);

		return $children;
	}
}
