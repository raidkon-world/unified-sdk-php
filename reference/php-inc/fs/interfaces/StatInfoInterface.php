<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Результат stat() / lstat() с именованными полями (без числовых индексов PHP).
 */
interface StatInfoInterface
{
    public function getDev(): int;

    public function getIno(): int;

    public function getMode(): int;

    public function getNlink(): int;

    public function getUid(): int;

    public function getGid(): int;

    public function getRdev(): int;

    public function getSize(): int;

    public function getAtime(): int;

    public function getMtime(): int;

    public function getCtime(): int;

    public function getBlksize(): int;

    public function getBlocks(): int;

    /** Права доступа без типа файла (mode & 07777), например 0644. */
    public function perms(): int;

    /** Тип узла из старших битов mode (аналог filetype по stat). */
    public function pathType(): PathType;
}
