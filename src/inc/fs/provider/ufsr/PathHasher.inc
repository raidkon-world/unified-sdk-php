<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class PathHasher
{
	public static function hash(string $internalPath, int $seed): int
	{
		$hex = \hash('xxh3', $internalPath, false, ['seed' => $seed]);

		// hexdec(64-bit) → float на PHP 8.4; берём 60 бит, этого хватает для sorted-hash index.
		return \hexdec(\substr($hex, 0, 15));
	}
}
