<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/** Поведение при существующем целевом файле. */
enum WriteConflictPolicy
{
    /** Перезаписать существующий файл. */
    case Overwrite;

    /** Бросить AlreadyExistsException / null при mute, если файл уже есть. */
    case FailIfExists;
}
