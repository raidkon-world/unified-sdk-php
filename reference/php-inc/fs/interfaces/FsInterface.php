<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

use raidkon\unified\stream\interfaces\StreamInterface;

interface FsInterface
{
    public function getRootDir(): string;

    public function isOwn(string $path): bool;

    public function entities(string $path): PathIteratorInterface;

    public function clearCache(?string $path): void;

    public function getInfo(string $path): EntityInfoInterface;

    public function getContent(string $path, ?ReadOptionInterface $option = null): ?string;

    public function putContent(string $path, string $data, ?WriteOptionInterface $option = null): ?int;

    public function open(string $path, string $mode, ?OpenOptionInterface $option = null): ?StreamInterface;

    public function hash(string $path, string $algorithm, ?HashOptionInterface $option = null): ?string;

    public function setChmod(string $path, int $permissions): ?bool;

    public function setChown(string $path, int|string $user): ?bool;

    public function setChgrp(string $path, int|string $group): ?bool;

    public function touch(string $path, ?int $mtime = null, ?int $atime = null): ?bool;

    public function unlink(string $path, ?StreamInterface $context = null): ?bool;

    public function mkdir(string $path, ?DirOptionInterface $option = null): ?bool;

    public function rmdir(string $path, ?StreamInterface $context = null): ?bool;

    public function renameTo(string $path, string $destination, ?StreamInterface $context = null): ?bool;

    public function copyTo(string $path, string $destination, ?StreamInterface $context = null): ?bool;

    public function linkTo(string $path, string $link, ?StreamInterface $context = null): ?bool;

    public function symlinkTo(string $path, string $target): ?bool;

    public function realpath(string $path): ?string;

    public function isUpload(string $path): bool;

    public function moveUpload(string $from, string $to): bool;

    public function diskFreeSpace(?string $path): float|false;

    public function diskTotalSpace(?string $path): float|false;

    /** Поддерживает ли backend буферизацию записи (например startBuffering/stopBuffering). */
    public function isBuffering(): bool;

    public function startBuffering(): void;

    public function stopBuffering(): void;

    /**
     * Создать дерево из registry (каталоги + пустые файлы, mode/uid/gid).
     * Конкретная FS решает, как материализовать записи.
     */
    public function initRegistryFiles(RegistryFilesInterface $registry): void;
}
