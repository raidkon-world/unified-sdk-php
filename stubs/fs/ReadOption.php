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
    )  {}

    public function isUseIncludePath(): bool
     {}

    public function getContext(): ?StreamInterface
     {}

    public function getOffset(): int
     {}

    public function getLength(): ?int
     {}
}
