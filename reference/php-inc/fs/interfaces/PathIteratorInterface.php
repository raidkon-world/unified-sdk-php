<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * @extends \Iterator<int, EntityInterface>
 */
interface PathIteratorInterface extends \Iterator
{
    public function current(): EntityInterface;

    public function key(): int;
}
