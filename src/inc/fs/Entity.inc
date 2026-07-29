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
	{
		$this->fs = FsRegistry::resolve($this->path);
	}

	public function __toString(): string
	{
		return $this->path->getPath();
	}

	public function getPath(): PathInterface
	{
		return $this->path;
	}

	public function getInfo(): EntityInfoInterface
	{
		return $this->fs->getInfo($this->path->getPath());
	}

	public function getContent(?ReadOptionInterface $option = null): ?string
	{
		if ($this->fs === null) {
			throw new NotFoundException('Cannot resolve: ' . $this->path->getPath());
		}

		return self::guarded(fn (): string => $this->fs->getContent($this->path->getPath(), $option)
			?? throw new ReadException('Cannot read: ' . $this->path->getPath()));
	}

	public function putContent(string $data, ?WriteOptionInterface $option = null): ?int
	{
		if ($this->fs === null) {
			throw new NotFoundException('Cannot resolve: ' . $this->path->getPath());
		}

		return self::guarded(fn (): int => $this->fs->putContent($this->path->getPath(), $data, $option)
			?? throw new WriteException('Cannot write: ' . $this->path->getPath()));
	}

	public function open(string $mode, ?OpenOptionInterface $option = null): ?StreamInterface
	{
		if ($this->fs === null) {
			throw new NotFoundException('Cannot resolve: ' . $this->path->getPath());
		}

		return self::guarded(fn (): ?StreamInterface => $this->fs->open($this->path->getPath(), $mode, $option)
			?? throw new OpenException('Cannot open: ' . $this->path->getPath()));
	}

	public function exists(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->exists();
	}

	public function isFile(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->isFile();
	}

	public function isDir(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->isDir();
	}

	public function isLink(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->isLink();
	}

	public function isReadable(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->isReadable();
	}

	public function isWritable(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->isWritable();
	}

	public function isExecutable(): bool
	{
		return $this->fs->getInfo($this->path->getPath())->isExecutable();
	}

	public function getStat(): ?StatInfoInterface
	{
		return $this->fs->getInfo($this->path->getPath())->getStat();
	}

	public function getLstat(): ?StatInfoInterface
	{
		return $this->fs->getInfo($this->path->getPath())->getLstat();
	}

	public function getMimeContentType(): ?string
	{
		return $this->fs->getInfo($this->path->getPath())->getMimeContentType();
	}

	public function getLinkTarget(): ?string
	{
		return $this->fs->getInfo($this->path->getPath())->getLinkTarget();
	}

	public function getLinkInfo(): ?int
	{
		return $this->fs->getInfo($this->path->getPath())->getLinkInfo();
	}

	public function dirname(int $levels = 1): string
	{
		return $this->path->getInfo()->getDirname($levels) ?? '';
	}

	public function basename(string $suffix = ''): string
	{
		$base = $this->path->getInfo()->getBasename() ?? '';
		if ($suffix !== '' && \str_ends_with($base, $suffix)) {
			return \substr($base, 0, -\strlen($suffix));
		}

		return $base;
	}

	public function hash(string $algorithm, ?HashOptionInterface $option = null): ?string
	{
		return self::guarded(fn (): string => $this->fs->hash($this->path->getPath(), $algorithm, $option)
			?? throw new ReadException('Cannot hash: ' . $this->path->getPath()));
	}

	public function setChmod(int $permissions): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->setChmod($this->path->getPath(), $permissions));
	}

	public function setChown(int|string $user): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->setChown($this->path->getPath(), $user));
	}

	public function setChgrp(int|string $group): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->setChgrp($this->path->getPath(), $group));
	}

	public function touch(?int $mtime = null, ?int $atime = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->touch($this->path->getPath(), $mtime, $atime));
	}

	public function unlink(?StreamInterface $context = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->unlink($this->path->getPath(), $context));
	}

	public function mkdir(?DirOptionInterface $option = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->mkdir($this->path->getPath(), $option));
	}

	public function rmdir(?StreamInterface $context = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->rmdir($this->path->getPath(), $context));
	}

	public function renameTo(EntityInterface $destination, ?StreamInterface $context = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->renameTo(
			$this->path->getPath(),
			$destination->getPath()->getPath(),
			$context,
		));
	}

	public function copyTo(EntityInterface $destination, ?StreamInterface $context = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->copyTo(
			$this->path->getPath(),
			$destination->getPath()->getPath(),
			$context,
		));
	}

	public function linkTo(EntityInterface $link, ?StreamInterface $context = null): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->linkTo(
			$this->path->getPath(),
			$link->getPath()->getPath(),
			$context,
		));
	}

	public function symlinkTo(string $target): ?bool
	{
		return self::guardedBool(fn (): bool => (bool) $this->fs->symlinkTo($this->path->getPath(), $target));
	}

	public function realpath(): ?string
	{
		return self::guarded(function (): string {
			$resolved = $this->fs->realpath($this->path->getPath());
			if (!\is_string($resolved) || $resolved === '') {
				throw new NotFoundException('Cannot resolve: ' . $this->path->getPath());
			}

			return AliasRegistry::resolve($resolved);
		});
	}

	/**
	 * @template T
	 * @param \Closure(): T $fn
	 * @return T|null
	 */
	private static function guarded(\Closure $fn): mixed
	{
		try {
			return $fn();
		} catch (FsException $e) {
			if (Rule::isMuted(Rule::FS)) {
				return null;
			}
			throw $e;
		}
	}

	/** @param \Closure(): bool $fn */
	private static function guardedBool(\Closure $fn): ?bool
	{
		$result = self::guarded($fn);

		return $result === null ? null : (bool) $result;
	}
}
