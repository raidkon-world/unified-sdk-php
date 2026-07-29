<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

use raidkon\unified\stream\interfaces\StreamInterface;

interface WriteOptionInterface
{
    public function getMode(): WriteMode;

    public function getConflict(): WriteConflictPolicy;

    public function getCreateParents(): CreateParentsPolicy;

    public function getAtomic(): AtomicWriteStrategy;

    public function isLock(): bool;

    public function getContext(): ?StreamInterface;
}
