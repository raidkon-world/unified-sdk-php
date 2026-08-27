<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Запись запрещена (аналог is_writable === false при попытке write). */
class NotWritableException extends Exception
{
}
