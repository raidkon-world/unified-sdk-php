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
	{
		\raidkon\unified\fs\handler\registry\register($pathPrefix, $handler, $priority);
	}

	public static function unregister(FsInterface $handler): void
	{
		\raidkon\unified\fs\handler\registry\unregister($handler);
	}

	public static function unregisterByPrefix(string $pathPrefix): void
	{
		\raidkon\unified\fs\handler\registry\unregisterByPrefix($pathPrefix);
	}

	public static function clear(): void
	{
		\raidkon\unified\fs\handler\registry\clear();
	}

	public static function has(string $pathPrefix): bool
	{
		return \raidkon\unified\fs\handler\registry\has($pathPrefix);
	}

	public static function list(): array
	{
		/** @var list<string> */
		return \raidkon\unified\fs\handler\registry\list();
	}

	public static function get(string $pathPrefix): ?FsInterface
	{
		// Точный prefix из register(); без fallback (см. resolve() + NativeFs).
		if (!self::has($pathPrefix)) {
			return null;
		}

		$handler = \raidkon\unified\fs\handler\registry\get($pathPrefix);

		if (!$handler instanceof FsInterface) {
			throw new \LogicException('raidkon\\unified\\fs\\handler\\registry\\get must return FsInterface');
		}

		return $handler;
	}

	public static function resolve(PathInterface $path): FsInterface
	{
		$handler = \raidkon\unified\fs\handler\registry\resolve($path);

		if (!$handler instanceof FsInterface) {
			throw new \LogicException('raidkon\\unified\\fs\\handler\\registry\\resolve must return FsInterface');
		}

		return $handler;
	}

	public static function native(): FsInterface
	{
		$handler = \raidkon\unified\fs\handler\registry\native();

		if (!$handler instanceof FsInterface) {
			throw new \LogicException('raidkon\\unified\\fs\\handler\\registry\\native must return FsInterface');
		}

		return $handler;
	}
}
