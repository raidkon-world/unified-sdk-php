<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

enum RegistryEntryType: string
{
    case Dir = 'dir';
    case File = 'file';
}
