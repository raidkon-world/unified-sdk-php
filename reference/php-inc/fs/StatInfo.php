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
    ) {
    }

    public function getDev(): int
    {
        return $this->dev;
    }

    public function getIno(): int
    {
        return $this->ino;
    }

    public function getMode(): int
    {
        return $this->mode;
    }

    public function getNlink(): int
    {
        return $this->nlink;
    }

    public function getUid(): int
    {
        return $this->uid;
    }

    public function getGid(): int
    {
        return $this->gid;
    }

    public function getRdev(): int
    {
        return $this->rdev;
    }

    public function getSize(): int
    {
        return $this->size;
    }

    public function getAtime(): int
    {
        return $this->atime;
    }

    public function getMtime(): int
    {
        return $this->mtime;
    }

    public function getCtime(): int
    {
        return $this->ctime;
    }

    public function getBlksize(): int
    {
        return $this->blksize;
    }

    public function getBlocks(): int
    {
        return $this->blocks;
    }

    /** Права доступа без типа файла (mode & 07777), например 0644. */
    public function perms(): int
    {
        return $this->mode & 0o7777;
    }

    /** Тип узла из старших битов mode (аналог filetype по stat). */
    public function pathType(): PathType
    {
        return match ($this->mode & 0o170000) {
            0o040000 => PathType::Dir,
            0o120000 => PathType::Link,
            0o100000 => PathType::File,
            0o010000 => PathType::Fifo,
            0o020000 => PathType::Char,
            0o060000 => PathType::Block,
            0o140000 => PathType::Socket,
            default => PathType::Unknown,
        };
    }
}
