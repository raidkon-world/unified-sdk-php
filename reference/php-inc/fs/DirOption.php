<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\DirOptionInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

final readonly class DirOption implements DirOptionInterface
{
    public function __construct(
        public int $permissions = 0777,
        public bool $recursive = false,
        public ?StreamInterface $context = null,
    ) {
    }

    public function getPermissions(): int
    {
        return $this->permissions;
    }

    public function isRecursive(): bool
    {
        return $this->recursive;
    }

    public function getContext(): ?StreamInterface
    {
        return $this->context;
    }
}
