<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** stat/lstat не удался при существующем узле или внутренняя ошибка метаданных. */
class StatException extends Exception
{
}
