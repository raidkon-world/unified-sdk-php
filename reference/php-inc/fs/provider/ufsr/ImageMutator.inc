<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class ImageMutator
{
	public function __construct(
		private readonly Image $image,
		private Superblock $superblock,
		private ClustersBlock $clusters,
	) {
	}

	public function superblock(): Superblock
	{
		return $this->superblock;
	}

	public function refresh(): void
	{
		$this->superblock = Superblock::read($this->image);
		$this->clusters = ClustersBlock::fromImage($this->image, $this->superblock);
	}

	private function withImageLock(callable $fn): mixed
	{
		for ($attempt = 0; $attempt < 40; $attempt++) {
			if ($this->image->flock(LOCK_EX | LOCK_NB)) {
				try {
					$result = $fn();
					$this->image->sync();

					return $result;
				} finally {
					$this->image->flock(LOCK_UN);
					SidecarLocks::cleanupLocks($this->image, $this->clusters, $this->superblock);
					$this->refresh();
				}
			}
			\usleep((int) \min(50_000 * (2 ** $attempt), 2_000_000));
			$this->refresh();
		}

		throw new \RuntimeException('cannot lock UFSR image');
	}

	private function allocatePayloadPage(
		int $parentPage,
		string $type,
		int $needBytes,
		int $excludeStart,
		int $excludeEnd,
	): int {
		for ($attempt = 0; $attempt < 8; $attempt++) {
			$offset = FreeListAllocator::allocate($this->image, $this->clusters, $this->superblock, $type, $needBytes);
			if ($offset + $needBytes <= $excludeStart || $offset >= $excludeEnd) {
				return $offset;
			}
			$tail = $this->superblock->size;
			$this->superblock = FreeListAllocator::growImage($this->image, $this->clusters, $this->superblock, $type, $needBytes);

			return $tail;
		}

		throw new \RuntimeException('cannot allocate payload outside directory children');
	}

	public function createEntry(
		string $internalPath,
		int $childType,
		int $mode,
		int $uid,
		int $gid,
		string $payload,
	): void {
		$this->withImageLock(function () use ($internalPath, $childType, $mode, $uid, $gid, $payload): void {
			$name = InternalPath::basename($internalPath);
			$parentPage = DirectoryWriter::parentPageForInternal($this->image, $this->superblock, $this->clusters, $internalPath);
			$childSize = ChildRecord::sizeBytes($this->clusters, $childType, $name);
			$dirHeader = DirectoryReader::readHeader($this->image, $this->clusters, $parentPage);
			$excludeStart = $dirHeader->childrenStart;
			$excludeEnd = $dirHeader->endOffset + $childSize;

			$pageType = match ($childType) {
				Constants::CHILD_TYPE_DIR => Constants::PAGE_TYPE_DIR,
				Constants::CHILD_TYPE_SYMLINK => Constants::PAGE_TYPE_SYMLINK,
				default => Constants::PAGE_TYPE_FILE,
			};

			if ($childType === Constants::CHILD_TYPE_DIR) {
				$parentPathBytes = $internalPath;
				$headerSize = PageLayout::headerSize(Constants::PAGE_TYPE_DIR, $this->clusters, false);
				$dirHeaderBytes = Wire::packU64le(\strlen($parentPathBytes)) . $parentPathBytes . Wire::packU64le(0);
				$pageSize = $this->clusters->pageSizeBytes(
					Constants::PAGE_TYPE_DIR,
					$this->clusters->pickDirCluster(\strlen($dirHeaderBytes), $headerSize),
				);
				$contentOffset = $this->allocatePayloadPage($parentPage, 'dir', $pageSize, $excludeStart, $excludeEnd);
				$clusterType = $this->clusters->pickDirCluster(\strlen($dirHeaderBytes), $headerSize);
				$endOffset = $contentOffset + $headerSize + 16 + \strlen($parentPathBytes);
				$dirHeaderBytes = Wire::packU64le(\strlen($parentPathBytes)) . $parentPathBytes . Wire::packU64le($endOffset);
				$page = PageLayout::encodeFirstPage(Constants::PAGE_TYPE_DIR, $clusterType, $this->clusters, 0, $dirHeaderBytes);
				$this->image->write($contentOffset, $page);
				$payloadPlan = new PayloadPlan($clusterType, Constants::PAGE_TYPE_DIR, 1, 0, [$contentOffset]);
			} else {
				$payloadPlan = PayloadWriter::allocateAndWrite(
					$this->image,
					$this->clusters,
					$this->superblock,
					$pageType,
					$payload,
					$parentPage,
					$excludeStart,
					$excludeEnd,
				);
			}

			$childOffset = DirectoryWriter::reserveChild(
				$this->image,
				$this->clusters,
				$this->superblock,
				$parentPage,
				$childSize,
			);

			$encoded = ChildRecord::encode(
				$this->clusters,
				$childType,
				$mode,
				$uid,
				$gid,
				$name,
				\strlen($payload),
				$payloadPlan->clusterType,
				$payloadPlan->pages,
				$payloadPlan->pageOffsets[0],
			);
			DirectoryWriter::writeBytes($this->image, $this->clusters, $this->superblock, $parentPage, $childOffset, $encoded);
			IndexWriter::insert(
				$this->image,
				$this->clusters,
				$this->superblock,
				$internalPath,
				$parentPage,
				$childOffset,
				$payloadPlan->pageOffsets[0],
			);
		});
	}

	public function writeFileContent(string $internalPath, ResolvedEntry $entry, string $data): void
	{
		$this->withImageLock(function () use ($entry, $data): void {
			PayloadWriter::rewriteExisting($this->image, $this->clusters, $this->superblock, $entry, $data);
			ChildRecord::patchTimes($this->image, $entry->childOffset, mtime: \time(), atime: \time(), ctime: \time());
		});
	}

	public function deleteEntry(string $internalPath, ResolvedEntry $entry): void
	{
		$this->withImageLock(function () use ($internalPath, $entry): void {
			if ($entry->isDir()) {
				$children = DirectoryWriter::listActiveChildNames($this->image, $this->clusters, $entry->contentOffset);
				if ($children !== []) {
					throw new \RuntimeException('ENOTEMPTY');
				}
			}
			$child = ChildRecord::read($this->image, $this->clusters, $entry->childOffset);
			$pageType = $entry->isDir()
				? Constants::PAGE_TYPE_DIR
				: ($entry->isSymlink() ? Constants::PAGE_TYPE_SYMLINK : Constants::PAGE_TYPE_FILE);
			FreeListAllocator::releaseChain(
				$this->image,
				$this->clusters,
				$this->superblock,
				$entry->contentOffset,
				$child->pages,
				$pageType,
				$child->clusterType,
			);
			ChildRecord::patchDeleted($this->image, $entry->childOffset, true);
			IndexWriter::remove($this->image, $this->clusters, $this->superblock, $internalPath);
		});
	}

	public function mutateMetadata(
		ResolvedEntry $entry,
		?int $mode = null,
		?int $uid = null,
		?int $gid = null,
		?int $mtime = null,
		?int $atime = null,
	): void {
		$this->withImageLock(function () use ($entry, $mode, $uid, $gid, $mtime, $atime): void {
			ChildRecord::patchModeOwner($this->image, $entry->childOffset, $mode, $uid, $gid);
			ChildRecord::patchTimes($this->image, $entry->childOffset, $mtime, $atime, \time());
		});
	}

	public function ensureDirectory(string $internalPath, int $mode, int $uid, int $gid, bool $recursive): void
	{
		if ($internalPath === '') {
			return;
		}
		$trusted = true;
		$existing = PathResolver::resolve($this->image, $this->superblock, $this->clusters, $internalPath, $trusted, true);
		if ($existing !== null) {
			if (!$existing->isDir()) {
				throw new \RuntimeException('EEXIST');
			}

			return;
		}
		if ($recursive) {
			$parent = InternalPath::dirname($internalPath);
			if ($parent !== '') {
				$this->ensureDirectory($parent, $mode, $uid, $gid, true);
			}
		}
		$this->createEntry($internalPath, Constants::CHILD_TYPE_DIR, $mode, $uid, $gid, '');
	}
}
