<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * План структуры контейнера при pack (директории и файлы-заглушки до записи содержимого).
 */
interface RegistryFilesInterface extends RegistryFilesMutatorInterface
{
    /** @return list<RegistryEntryInterface> */
    public function all(): array;
}
