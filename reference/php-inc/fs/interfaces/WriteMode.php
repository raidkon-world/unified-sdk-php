<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/** Как записать данные в файл (аналог file_put_contents без битовых флагов). */
enum WriteMode
{
    /** Заменить содержимое целиком (truncate + write). */
    case Replace;

    /** Дописать в конец (FILE_APPEND). */
    case Append;
}
