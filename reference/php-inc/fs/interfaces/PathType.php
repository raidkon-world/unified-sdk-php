<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Тип узла FS (соответствует возвращаемым значениям PHP filetype()).
 */
enum PathType: string
{
    case File = 'file';
    case Dir = 'dir';
    case Link = 'link';
    case Fifo = 'fifo';
    case Char = 'char';
    case Block = 'block';
    case Socket = 'socket';
    case Unknown = 'unknown';
}
