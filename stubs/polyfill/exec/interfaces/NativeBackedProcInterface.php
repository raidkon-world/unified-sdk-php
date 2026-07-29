<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec\interfaces;

interface NativeBackedProcInterface
{
    public function getNativeResource(): mixed;
}
