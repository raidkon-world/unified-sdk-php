<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\HashOptionInterface;

final readonly class HashOption implements HashOptionInterface
{
    public function __construct(
        public bool $binary = false,
    ) {
    }

    public function isBinary(): bool
    {
        return $this->binary;
    }
}
