<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

use Closure;

interface EntitiesOptionInterface
{
    public function isSkipDotDirs(): bool;

    public function isRecursive(): bool;

    public function getFilter(): ?Closure;

    public function createIteratorOptions(): IteratorOptionInterface;
}
