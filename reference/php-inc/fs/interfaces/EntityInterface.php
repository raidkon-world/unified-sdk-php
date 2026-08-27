<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Один узел unified FS + операции.
 *
 * Ошибки: по умолчанию throw ({@see \raidkon\unified\exceptions\fs\Exception}).
 * При {@see \raidkon\unified\exceptions\Rule::mute}(\raidkon\unified\exceptions\Rule::FS) — null (не false, в отличие от PHP).
 * exists / isFile / … — bool; false = «нет», не ошибка.
 */
interface EntityInterface
{
    public function __toString(): string;

    public function getPath(): PathInterface;

    public function getInfo(): EntityInfoInterface;

    /**
     * @return null при ошибке и Rule::mute(FS)
     *
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\NotReadableException
     * @throws \raidkon\unified\exceptions\fs\ReadException
     */
    public function getContent(?ReadOptionInterface $option = null): ?string;

    /**
     * @return null при ошибке и Rule::mute(FS)
     *
     * @throws \raidkon\unified\exceptions\fs\NotWritableException
     * @throws \raidkon\unified\exceptions\fs\WriteException
     * @throws \raidkon\unified\exceptions\fs\AlreadyExistsException
     */
    public function putContent(string $data, ?WriteOptionInterface $option = null): ?int;

    /**
     * @return StreamInterface|null null при ошибке и Rule::mute(FS)
     *
     * @throws \raidkon\unified\exceptions\fs\OpenException
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\NotReadableException
     * @throws \raidkon\unified\exceptions\fs\NotWritableException
     */
    public function open(string $mode, ?OpenOptionInterface $option = null): ?StreamInterface;

    public function exists(): bool;

    public function isFile(): bool;

    public function isDir(): bool;

    public function isLink(): bool;

    public function isReadable(): bool;

    public function isWritable(): bool;

    public function isExecutable(): bool;

    /**
     * @return null при ошибке и Rule::mute(FS)
     *
     * @throws \raidkon\unified\exceptions\fs\HashException
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\NotReadableException
     * @throws \raidkon\unified\exceptions\fs\ReadException
     */
    public function hash(string $algorithm, ?HashOptionInterface $option = null): ?string;

    /**
     * @return true|null true при успехе; null при ошибке и Rule::mute(FS). Никогда false.
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\PermissionException
     */
    public function setChmod(int $permissions): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\PermissionException
     */
    public function setChown(int|string $user): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\PermissionException
     */
    public function setChgrp(int|string $group): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     */
    public function touch(?int $mtime = null, ?int $atime = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\OperationException
     */
    public function unlink(?StreamInterface $context = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\AlreadyExistsException
     */
    public function mkdir(?DirOptionInterface $option = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\TypeException
     * @throws \raidkon\unified\exceptions\fs\OperationException
     */
    public function rmdir(?StreamInterface $context = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\AlreadyExistsException
     */
    public function renameTo(EntityInterface $destination, ?StreamInterface $context = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\NotReadableException
     * @throws \raidkon\unified\exceptions\fs\NotWritableException
     */
    public function copyTo(EntityInterface $destination, ?StreamInterface $context = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\OperationException
     * @throws \raidkon\unified\exceptions\fs\AlreadyExistsException
     */
    public function linkTo(EntityInterface $link, ?StreamInterface $context = null): ?bool;

    /**
     * @return true|null
     *
     * @throws \raidkon\unified\exceptions\fs\SymlinkException
     * @throws \raidkon\unified\exceptions\fs\OperationException
     */
    public function symlinkTo(string $target): ?bool;

    /**
     * @return null если путь не резолвится (ошибка или Rule::mute(FS)). Никогда false.
     *
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\StatException
     */
    public function realpath(): ?string;
}
