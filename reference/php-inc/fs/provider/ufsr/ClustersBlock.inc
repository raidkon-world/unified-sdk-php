<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final readonly class ClustersBlock
{
	/** @param list<int> $dirSizesKib */
	/** @param list<int> $fileSizesKib */
	public function __construct(
		public array $dirSizesKib,
		public array $fileSizesKib,
		public int $dunBits,
		public int $funBits,
	) {
	}

	public static function fromImage(Image $image, Superblock $superblock): self
	{
		$raw = $image->read(Constants::CLUSTERS_OFFSET, $superblock->clustersLength);

		return self::fromString($raw);
	}

	public static function fromString(string $raw): self
	{
		$parts = \explode(';', $raw, 2);
		$dirPart = $parts[0] ?? '';
		$filePart = $parts[1] ?? '';
		$dirSizes = self::parsePart($dirPart);
		$fileSizes = self::parsePart($filePart);
		$dunBits = self::bitsForCount(\count($dirSizes));
		$funBits = self::bitsForCount(\count($fileSizes));

		return new self($dirSizes, $fileSizes, $dunBits, $funBits);
	}

	public function serialize(): string
	{
		return self::formatPart($this->dirSizesKib) . ';' . self::formatPart($this->fileSizesKib);
	}

	/** @return list<int> */
	private static function parsePart(string $part): array
	{
		if ($part === '') {
			return [];
		}
		$values = [];
		foreach (\explode('.', $part) as $token) {
			if ($token === '') {
				continue;
			}
			$values[] = (int) $token;
		}

		return $values;
	}

	/** @param list<int> $sizes */
	private static function formatPart(array $sizes): string
	{
		return \implode('.', \array_map('strval', $sizes));
	}

	private static function bitsForCount(int $count): int
	{
		if ($count <= 1) {
			return 1;
		}

		return (int) \ceil(\log($count, 2));
	}

	public function dirTypeBytes(): int
	{
		return (int) \ceil($this->dunBits / 8);
	}

	public function fileTypeBytes(): int
	{
		return (int) \ceil($this->funBits / 8);
	}

	public function pageSizeBytes(int $pageType, int $clusterType): int
	{
		$sizes = $pageType === Constants::PAGE_TYPE_DIR ? $this->dirSizesKib : $this->fileSizesKib;
		if (!isset($sizes[$clusterType])) {
			throw new \RuntimeException('invalid cluster_type');
		}

		return $sizes[$clusterType] * 1024;
	}

	public function pickDirCluster(int $needContentBytes, int $headerBytes): int
	{
		return $this->pickCluster($this->dirSizesKib, $needContentBytes + $headerBytes);
	}

	public function pickFileCluster(int $payloadBytes, int $headerBytes): int
	{
		return $this->pickCluster($this->fileSizesKib, $payloadBytes + $headerBytes);
	}

	/** @param list<int> $sizesKib */
	private function pickCluster(array $sizesKib, int $needBytes): int
	{
		foreach ($sizesKib as $index => $kib) {
			if ($kib * 1024 >= $needBytes) {
				return $index;
			}
		}
		$last = \count($sizesKib) - 1;
		if ($last < 0) {
			throw new \RuntimeException('empty cluster list');
		}

		return $last;
	}
}
