<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/** Создание родительских каталогов перед записью. */
enum CreateParentsPolicy
{
    /** Не создавать; ошибка, если родительского каталога нет. */
    case Skip;

    /** mkdir -p для недостающих родителей. */
    case Create;
}
