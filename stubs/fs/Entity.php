<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\exceptions\fs\Exception as FsException;
use raidkon\unified\exceptions\fs\NotFoundException;
use raidkon\unified\exceptions\fs\OpenException;
use raidkon\unified\exceptions\fs\ReadException;
use raidkon\unified\exceptions\fs\WriteException;
use raidkon\unified\exceptions\Rule;
use raidkon\unified\fs\interfaces\DirOptionInterface;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\HashOptionInterface;
use raidkon\unified\fs\interfaces\OpenOptionInterface;
use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\ReadOptionInterface;
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\fs\interfaces\WriteOptionInterface;
use raidkon\unified\stream\interfaces\StreamInterface;

final class Entity implements EntityInterface
{
	private ?FsInterface $fs = null;

	public function __construct(private PathInterface $path)
	 {}

	public function __toString(): string
	 {}

	public function getPath(): PathInterface
	 {}

	public function getInfo(): EntityInfoInterface
	 {}

	public function getContent(?ReadOptionInterface $option = null): ?string
	 {}

	public function putContent(string $data, ?WriteOptionInterface $option = null): ?int
	 {}

	public function open(string $mode, ?OpenOptionInterface $option = null): ?StreamInterface
	 {}

	public function exists(): bool
	 {}

	public function isFile(): bool
	 {}

	public function isDir(): bool
	 {}

	public function isLink(): bool
	 {}

	public function isReadable(): bool
	 {}

	public function isWritable(): bool
	 {}

	public function isExecutable(): bool
	 {}

	public function getStat(): ?StatInfoInterface
	 {}

	public function getLstat(): ?StatInfoInterface
	 {}

	public function getMimeContentType(): ?string
	 {}

	public function getLinkTarget(): ?string
	 {}

	public function getLinkInfo(): ?int
	 {}

	public function dirname(int $levels = 1): string
	 {}

	public function basename(string $suffix = ''): string
	 {}

	public function hash(string $algorithm, ?HashOptionInterface $option = null): ?string
	 {}

	public function setChmod(int $permissions): ?bool
	 {}

	public function setChown(int|string $user): ?bool
	 {}

	public function setChgrp(int|string $group): ?bool
	 {}

	public function touch(?int $mtime = null, ?int $atime = null): ?bool
	 {}

	public function unlink(?StreamInterface $context = null): ?bool
	 {}

	public function mkdir(?DirOptionInterface $option = null): ?bool
	 {}

	public function rmdir(?StreamInterface $context = null): ?bool
	 {}

	public function renameTo(EntityInterface $destination, ?StreamInterface $context = null): ?bool
	 {}

	public function copyTo(EntityInterface $destination, ?StreamInterface $context = null): ?bool
	 {}

	public function linkTo(EntityInterface $link, ?StreamInterface $context = null): ?bool
	 {}

	public function symlinkTo(string $target): ?bool
	 {}

	public function realpath(): ?string
	 {}

	/**
	 * @template T
	 * @param \Closure(): T $fn
	 * @return T|null
	 */
	private static function guarded(\Closure $fn): mixed
	 {}

	/** @param \Closure(): bool $fn */
	private static function guardedBool(\Closure $fn): ?bool
	 {}
}
