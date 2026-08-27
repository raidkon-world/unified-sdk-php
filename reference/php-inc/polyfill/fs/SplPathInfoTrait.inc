<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\Path;

trait SplPathInfoTrait
{
	protected string $path;

	private function splInfo(): EntityInfoInterface
	{
		return spl_path_info($this->path);
	}

	public function getPathname(): string
	{
		return $this->path;
	}

	public function getPath(): string
	{
		return Path::of($this->path)->getInfo()->getDirname(1) ?? '';
	}

	public function getFilename(): string
	{
		return Path::of($this->path)->getInfo()->getBasename() ?? '';
	}

	public function getRealPath(): string|false
	{
		$rp = Path::of($this->path)->entity()->realpath();
		if (\is_string($rp) && $rp !== '') {
			return $rp;
		}

		return $this->path !== '' ? $this->path : false;
	}

	public function isFile(): bool
	{
		return $this->splInfo()->isFile();
	}

	public function isDir(): bool
	{
		return $this->splInfo()->isDir();
	}

	public function isLink(): bool
	{
		return $this->splInfo()->isLink();
	}

	public function isReadable(): bool
	{
		return $this->splInfo()->isReadable();
	}

	public function isWritable(): bool
	{
		return $this->splInfo()->isWritable();
	}

	public function isExecutable(): bool
	{
		return $this->splInfo()->isExecutable();
	}

	public function getSize(): int|false
	{
		$size = $this->splInfo()->getSize();

		return $size !== null ? $size : false;
	}

	public function getMTime(): int
	{
		return (int) ($this->splInfo()->getModificationTime() ?? 0);
	}

	public function getATime(): int
	{
		return (int) ($this->splInfo()->getAccessTime() ?? 0);
	}

	public function getCTime(): int
	{
		return (int) ($this->splInfo()->getMetadataChangeTime() ?? 0);
	}

	public function getPerms(): int
	{
		return (int) ($this->splInfo()->getPerms() ?? 0);
	}

	public function getOwner(): int
	{
		return (int) ($this->splInfo()->getOwner() ?? 0);
	}

	public function getGroup(): int
	{
		return (int) ($this->splInfo()->getGroup() ?? 0);
	}

	public function getInode(): int|false
	{
		$ino = $this->splInfo()->getInode();

		return $ino !== null ? $ino : false;
	}

	public function getType(): string|false
	{
		return spl_path_type_string($this->splInfo()->getType());
	}

	public function getLinkTarget(): string|false
	{
		$target = $this->splInfo()->getLinkTarget();

		return $target !== null && $target !== '' ? $target : false;
	}
}
