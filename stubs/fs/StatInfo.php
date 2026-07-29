<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\interfaces\StatInfoInterface;

/**
 * Результат stat() / lstat() с именованными полями (без числовых индексов PHP).
 */
final readonly class StatInfo implements StatInfoInterface
{
    public function __construct(
        /** ID устройства */
        public int $dev,
        /** Номер inode */
        public int $ino,
        /** Режим: тип файла + права (как mode в stat) */
        public int $mode,
        /** Число жёстких ссылок */
        public int $nlink,
        /** UID владельца */
        public int $uid,
        /** GID группы */
        public int $gid,
        /** ID устройства для special files; иначе 0 */
        public int $rdev,
        /** Размер в байтах */
        public int $size,
        /** Время последнего доступа (чтения) */
        public int $atime,
        /** Время последней модификации содержимого */
        public int $mtime,
        /** Время изменения метаданных inode */
        public int $ctime,
        /** Предпочитаемый размер блока I/O */
        public int $blksize,
        /** Занято блоков по 512 байт */
        public int $blocks,
    )  {}

    public function getDev(): int
     {}

    public function getIno(): int
     {}

    public function getMode(): int
     {}

    public function getNlink(): int
     {}

    public function getUid(): int
     {}

    public function getGid(): int
     {}

    public function getRdev(): int
     {}

    public function getSize(): int
     {}

    public function getAtime(): int
     {}

    public function getMtime(): int
     {}

    public function getCtime(): int
     {}

    public function getBlksize(): int
     {}

    public function getBlocks(): int
     {}

    /** Права доступа без типа файла (mode & 07777), например 0644. */
    public function perms(): int
     {}

    /** Тип узла из старших битов mode (аналог filetype по stat). */
    public function pathType(): PathType
     {}
}
