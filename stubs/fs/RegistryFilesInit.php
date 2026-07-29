<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\DirOption;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\RegistryFilesInterface;

/**
 * Стандартная инициализация дерева из {@see RegistryFilesInterface} (pack / registry manifest).
 */
final class RegistryFilesInit
{
	public static function apply(FsInterface $fs, RegistryFilesInterface $registry): void
	 {}
}
