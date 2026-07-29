<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/** Атомарность записи содержимого. */
enum AtomicWriteStrategy
{
    /** Прямая запись в целевой путь. */
    case None;

    /** Запись во временный файл в том же каталоге + rename поверх цели. */
    case TempAndRename;
}
