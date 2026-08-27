<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Ошибка мутации: chmod, chown, touch, unlink, mkdir, rename, copy, … */
class OperationException extends Exception
{
}
