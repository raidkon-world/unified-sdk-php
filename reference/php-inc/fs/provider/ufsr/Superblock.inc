<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class Superblock
{
	public function __construct(
		public int $rootPageOffset,
		public int $indexPageOffset,
		public int $clustersLength,
		public int $freeDirsClusterOffset,
		public int $freeFilesClusterOffset,
		public int $size,
	) {
	}

	public static function read(Image $image): self
	{
		$bytes = $image->read(0, Constants::SUPERBLOCK_SIZE);
		if (\strlen($bytes) !== Constants::SUPERBLOCK_SIZE || \substr($bytes, 0, 4) !== Constants::MAGIC) {
			throw new \RuntimeException('invalid UFSR superblock');
		}
		if (Wire::u32le($bytes, 4) !== Constants::FORMAT_VERSION) {
			throw new \RuntimeException('unsupported UFSR format version');
		}

		return new self(
			rootPageOffset: Wire::u64le($bytes, 8),
			indexPageOffset: Wire::u64le($bytes, 16),
			clustersLength: Wire::u64le($bytes, 24),
			freeDirsClusterOffset: Wire::u64le($bytes, 32),
			freeFilesClusterOffset: Wire::u64le($bytes, 40),
			size: Wire::u64le($bytes, 48),
		);
	}

	public function write(Image $image): void
	{
		$bytes = Constants::MAGIC
			. Wire::packU32le(Constants::FORMAT_VERSION)
			. Wire::packU64le($this->rootPageOffset)
			. Wire::packU64le($this->indexPageOffset)
			. Wire::packU64le($this->clustersLength)
			. Wire::packU64le($this->freeDirsClusterOffset)
			. Wire::packU64le($this->freeFilesClusterOffset)
			. Wire::packU64le($this->size);
		$image->write(0, $bytes);
	}

	public function dataRegionStart(): int
	{
		return Constants::CLUSTERS_OFFSET
			+ $this->clustersLength
			+ (2 * Constants::FREE_LIST_REGION_SIZE);
	}

	public function withIndexPageOffset(int $offset): self
	{
		return new self(
			$this->rootPageOffset,
			$offset,
			$this->clustersLength,
			$this->freeDirsClusterOffset,
			$this->freeFilesClusterOffset,
			$this->size,
		);
	}

	public function withSize(int $size): self
	{
		return new self(
			$this->rootPageOffset,
			$this->indexPageOffset,
			$this->clustersLength,
			$this->freeDirsClusterOffset,
			$this->freeFilesClusterOffset,
			$size,
		);
	}
}
