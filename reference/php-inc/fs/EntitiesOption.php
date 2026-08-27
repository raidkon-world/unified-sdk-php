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
    ) {
        $this->filter = $filter instanceof Closure
            ? $filter
            : ($filter !== null ? Closure::fromCallable($filter) : null);
    }

    public function isSkipDotDirs(): bool
    {
        return $this->skipDotDirs;
    }

    public function isRecursive(): bool
    {
        return $this->recursive;
    }

    public function getFilter(): ?Closure
    {
        return $this->filter;
    }

    public function createIteratorOptions(): IteratorOptionInterface
    {
        return new IteratorOption(
            skipDotDirs: $this->skipDotDirs,
            recursive: $this->recursive,
        );
    }
}
