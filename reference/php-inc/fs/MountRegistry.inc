<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

/**
 * C-backed primary virtual pack mount path (EMBED_MOUNT / embedcfg).
 */
final class MountRegistry
{
	public static function setPrimary(string $path): void
	{
		\raidkon\unified\fs\mount\registry\setPrimary($path);
	}

	public static function clearPrimary(): void
	{
		\raidkon\unified\fs\mount\registry\clearPrimary();
	}

	public static function primary(): ?string
	{
		$path = \raidkon\unified\fs\mount\registry\getPrimary();

		if ($path === null || $path === '') {
			return null;
		}

		return $path;
	}
}
