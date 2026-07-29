<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Ошибка symlink: readlink, link, symlink (аналог false от readlink / link / symlink). */
class SymlinkException extends Exception
{
}
