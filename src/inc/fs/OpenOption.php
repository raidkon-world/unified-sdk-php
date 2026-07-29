<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\OpenOptionInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

final readonly class OpenOption implements OpenOptionInterface
{
    public function __construct(
        public bool $useIncludePath = false,
        public ?StreamInterface $context = null,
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
}
