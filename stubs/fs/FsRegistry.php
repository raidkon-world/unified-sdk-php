<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\FsRegistryInterface;
use raidkon\unified\fs\interfaces\PathInterface;

/**
 * C-backed Fs handler registry (stream prefix → FsInterface).
 */
final class FsRegistry implements FsRegistryInterface
{
	public static function register(string $pathPrefix, FsInterface $handler, int $priority = 0): void
	 {}

	public static function unregister(FsInterface $handler): void
	 {}

	public static function unregisterByPrefix(string $pathPrefix): void
	 {}

	public static function clear(): void
	 {}

	public static function has(string $pathPrefix): bool
	 {}

	public static function list(): array
	 {}

	public static function get(string $pathPrefix): ?FsInterface
	 {}

	public static function resolve(PathInterface $path): FsInterface
	 {}

	public static function native(): FsInterface
	 {}
}
