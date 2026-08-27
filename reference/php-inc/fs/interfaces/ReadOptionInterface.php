<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

use raidkon\unified\stream\interfaces\StreamInterface;

interface ReadOptionInterface
{
    public function isUseIncludePath(): bool;

    public function getContext(): ?StreamInterface;

    public function getOffset(): int;

    public function getLength(): ?int;
}
