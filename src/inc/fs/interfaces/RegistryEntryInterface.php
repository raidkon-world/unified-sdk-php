<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Один узел плана pack: каталог или файл-заглушка до записи тела.
 */
interface RegistryEntryInterface
{
    public function getType(): RegistryEntryType;

    /** Относительный путь внутри контейнера (без ведущего /). */
    public function getPath(): string;

    public function getUid(): int;

    public function getGid(): int;

    /** Права без типа файла (mode & 07777). */
    public function getMode(): int;

    public function getSizeBytes(): int;

    public function isDir(): bool;

    public function isFile(): bool;
}
