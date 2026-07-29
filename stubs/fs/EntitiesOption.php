<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use Closure;
use raidkon\unified\fs\interfaces\EntitiesOptionInterface;
use raidkon\unified\fs\interfaces\IteratorOptionInterface;

final readonly class EntitiesOption implements EntitiesOptionInterface
{
    public ?Closure $filter;

    public function __construct(
        public bool $skipDotDirs = true,
        public bool $recursive = false,
        ?callable $filter = null,
    )  {}

    public function isSkipDotDirs(): bool
     {}

    public function isRecursive(): bool
     {}

    public function getFilter(): ?Closure
     {}

    public function createIteratorOptions(): IteratorOptionInterface
     {}
}
