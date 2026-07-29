<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

enum PathMode
{
    /** Дети каталога / mount — при первом заходе в узел (C: LAZY). */
    case Lazy;

    /** Полный prefetch путей при первой FS-op на Path. */
    case LoadFirstCall;
}
