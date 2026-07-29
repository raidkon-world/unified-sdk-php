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
	{
		$root = $fs->getRootDir();
		$fs->mkdir($root, new DirOption(permissions: 0755));
		$fs->setChown($root, 0);
		$fs->setChgrp($root, 0);

		foreach ($registry->all() as $entry) {
			$rel = \ltrim($entry->getPath(), '/');
			$entryPath = $root . '/' . $rel;
			$uid = $entry->getUid();
			$gid = $entry->getGid();
			$mode = $entry->getMode() & 07777;

			if ($entry->isDir()) {
				$fs->mkdir($entryPath, new DirOption(permissions: $mode));
				$fs->setChmod($entryPath, $mode);
				$fs->setChown($entryPath, $uid);
				$fs->setChgrp($entryPath, $gid);
				continue;
			}

			$fs->putContent($entryPath, '');
			$fs->setChmod($entryPath, $mode);
			$fs->setChown($entryPath, $uid);
			$fs->setChgrp($entryPath, $gid);
		}
	}
}
