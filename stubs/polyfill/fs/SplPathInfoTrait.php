<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\Path;

trait SplPathInfoTrait
{
	protected string $path;

	private function splInfo(): EntityInfoInterface
	 {}

	public function getPathname(): string
	 {}

	public function getPath(): string
	 {}

	public function getFilename(): string
	 {}

	public function getRealPath(): string|false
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

	public function getSize(): int|false
	 {}

	public function getMTime(): int
	 {}

	public function getATime(): int
	 {}

	public function getCTime(): int
	 {}

	public function getPerms(): int
	 {}

	public function getOwner(): int
	 {}

	public function getGroup(): int
	 {}

	public function getInode(): int|false
	 {}

	public function getType(): string|false
	 {}

	public function getLinkTarget(): string|false
	 {}
}
