<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\exec;

/**
 * Базовое исключение unified exec.
 * При {@see \raidkon\unified\exceptions\Rule::mute}(\raidkon\unified\exceptions\Rule::EXEC)
 * слой может вернуть null/false вместо throw (поведение задаёт polyfill/адаптер).
 */
class Exception extends \raidkon\unified\exceptions\Exception
{
}
