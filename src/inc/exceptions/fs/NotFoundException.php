<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Путь или узел не найден (аналог false от file_exists / fopen / file_get_contents). */
class NotFoundException extends Exception
{
}
