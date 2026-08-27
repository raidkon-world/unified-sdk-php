<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/**
 * Базовое исключение unified FS.
 * При {@see \raidkon\unified\exceptions\Rule::mute}(\raidkon\unified\exceptions\Rule::FS)
 * binding возвращает null вместо throw (не false, в отличие от PHP).
 */
class Exception extends \raidkon\unified\exceptions\Exception
{
}
