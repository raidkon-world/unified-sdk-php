<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\RegistryFilesInterface;

/**
 * Стандартная инициализация дерева из {@see RegistryFilesInterface} (pack / registry manifest).
 * Логика в C: {@see raidkon_unified_fs_registry_files_init_apply()}.
 */
final class RegistryFilesInit
{
	public static function apply(FsInterface $fs, RegistryFilesInterface $registry): void
	{
		\raidkon_unified_fs_registry_files_init_apply($fs, $registry);
	}
}
