<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

interface IteratorOptionInterface
{
    public function isSkipDotDirs(): bool;

    public function isRecursive(): bool;
}
