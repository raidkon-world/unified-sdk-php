<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\ReadOptionInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

final readonly class ReadOption implements ReadOptionInterface
{
    public function __construct(
        public bool $useIncludePath = false,
        public ?StreamInterface $context = null,
        public int $offset = 0,
        public ?int $length = null,
    ) {
    }

    public function isUseIncludePath(): bool
    {
        return $this->useIncludePath;
    }

    public function getContext(): ?StreamInterface
    {
        return $this->context;
    }

    public function getOffset(): int
    {
        return $this->offset;
    }

    public function getLength(): ?int
    {
        return $this->length;
    }
}
