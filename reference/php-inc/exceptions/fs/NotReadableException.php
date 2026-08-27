<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Чтение запрещено (аналог is_readable === false при попытке read). */
class NotReadableException extends Exception
{
}
