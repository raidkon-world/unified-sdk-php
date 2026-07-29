<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

use raidkon\unified\stream\interfaces\StreamInterface;

interface DirOptionInterface
{
    public function getPermissions(): int;

    public function isRecursive(): bool;

    public function getContext(): ?StreamInterface;
}
