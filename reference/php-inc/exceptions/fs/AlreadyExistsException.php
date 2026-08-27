<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Узел уже существует (создание, exclusive write, mkdir без recursive). */
class AlreadyExistsException extends Exception
{
}
