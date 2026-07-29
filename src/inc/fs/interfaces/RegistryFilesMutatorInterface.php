<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Построение плана inode при pack (до записи содержимого файлов).
 */
interface RegistryFilesMutatorInterface
{
    public function addDir(string $path, int $user, int $group, int $mode, int $sizeBytes = 0): void;

    public function addFile(string $path, int $user, int $group, int $mode, int $sizeBytes): void;
}
