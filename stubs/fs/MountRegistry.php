<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

/**
 * C-backed primary virtual pack mount path (EMBED_MOUNT / embedcfg).
 */
final class MountRegistry
{
	public static function setPrimary(string $path): void
	 {}

	public static function clearPrimary(): void
	 {}

	public static function primary(): ?string
	 {}
}
