<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\IteratorOptionInterface;

final readonly class IteratorOption implements IteratorOptionInterface
{
    public function __construct(
        public bool $skipDotDirs = true,
        public bool $recursive = false,
    ) {
    }

    public function isSkipDotDirs(): bool
    {
        return $this->skipDotDirs;
    }

    public function isRecursive(): bool
    {
        return $this->recursive;
    }
}
