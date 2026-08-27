<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions\fs;

/** Нет Fs-backend для пути (prefix не зарегистрирован). */
class HandlerNotFoundException extends Exception
{
}
