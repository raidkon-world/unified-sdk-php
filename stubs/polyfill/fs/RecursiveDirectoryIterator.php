<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\Path;

class RecursiveDirectoryIterator extends \RecursiveDirectoryIterator
{
	use SplIteratorBasenameTrait;

	private string $path;

	/** @var list<string> */
	private array $entries;

	private int $position = 0;

	private int $flags;

	public function __construct(string $path, int $flags = self::KEY_AS_PATHNAME)
	 {}

	/** @param list<string> $entries
	 * @return list<string>
	 */
	private static function filterEntries(array $entries, int $flags): array
	 {}

	public function rewind(): void
	 {}

	public function next(): void
	 {}

	public function valid(): bool
	 {}

	public function key(): string
	 {}

	public function isDot(): bool
	 {}

	public function getFilename(): string
	 {}

	public function getPathname(): string
	 {}

	public function getPath(): string
	 {}

	public function getFlags(): int
	 {}

	public function current(): SplFileInfo|string|static
	 {}

	public function getChildren(): static
	 {}

	public function hasChildren(bool $allowLinks = false): bool
	 {}
}
