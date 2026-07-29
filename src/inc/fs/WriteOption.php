<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\AtomicWriteStrategy;
use raidkon\unified\fs\interfaces\CreateParentsPolicy;
use raidkon\unified\fs\interfaces\WriteConflictPolicy;
use raidkon\unified\fs\interfaces\WriteMode;
use raidkon\unified\fs\interfaces\WriteOptionInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

final readonly class WriteOption implements WriteOptionInterface
{
    public function __construct(
        public WriteMode $mode = WriteMode::Replace,
        public WriteConflictPolicy $conflict = WriteConflictPolicy::Overwrite,
        public CreateParentsPolicy $createParents = CreateParentsPolicy::Skip,
        public AtomicWriteStrategy $atomic = AtomicWriteStrategy::None,
        /** Эксклюзивная блокировка на время записи (LOCK_EX). */
        public bool $lock = false,
        public ?StreamInterface $context = null,
    ) {
    }

    public function getMode(): WriteMode
    {
        return $this->mode;
    }

    public function getConflict(): WriteConflictPolicy
    {
        return $this->conflict;
    }

    public function getCreateParents(): CreateParentsPolicy
    {
        return $this->createParents;
    }

    public function getAtomic(): AtomicWriteStrategy
    {
        return $this->atomic;
    }

    public function isLock(): bool
    {
        return $this->lock;
    }

    public function getContext(): ?StreamInterface
    {
        return $this->context;
    }
}
