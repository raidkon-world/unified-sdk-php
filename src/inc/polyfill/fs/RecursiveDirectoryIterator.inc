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
	{
		$this->path = spl_path($path);
		if (!Path::of($this->path)->entity()->isDir()) {
			throw new \UnexpectedValueException(
				\sprintf('Cannot open directory: %s', $path),
			);
		}

		$this->flags = $flags;
		$this->entries = self::filterEntries(spl_dir_entries($this->path), $flags);

		parent::__construct('.', $flags);
	}

	/** @param list<string> $entries
	 * @return list<string>
	 */
	private static function filterEntries(array $entries, int $flags): array
	{
		if (($flags & self::SKIP_DOTS) === 0) {
			return $entries;
		}

		return \array_values(\array_filter(
			$entries,
			static fn (string $name): bool => $name !== '.' && $name !== '..',
		));
	}

	public function rewind(): void
	{
		$this->position = 0;
	}

	public function next(): void
	{
		$this->position++;
	}

	public function valid(): bool
	{
		return isset($this->entries[$this->position]);
	}

	public function key(): string
	{
		if (($this->flags & self::KEY_AS_FILENAME) !== 0) {
			return $this->getFilename();
		}

		return $this->getPathname();
	}

	public function isDot(): bool
	{
		$name = $this->getFilename();

		return $name === '.' || $name === '..';
	}

	public function getFilename(): string
	{
		return $this->entries[$this->position] ?? '';
	}

	public function getPathname(): string
	{
		$name = $this->getFilename();
		if ($name === '') {
			return '';
		}

		return spl_path($this->path . '/' . $name);
	}

	public function getPath(): string
	{
		return $this->path;
	}

	public function getFlags(): int
	{
		return $this->flags;
	}

	public function current(): SplFileInfo|string|static
	{
		if (($this->flags & self::CURRENT_AS_PATHNAME) !== 0) {
			return $this->getPathname();
		}

		if (($this->flags & self::CURRENT_AS_SELF) !== 0) {
			return $this;
		}

		return new SplFileInfo($this->getPathname());
	}

	public function getChildren(): static
	{
		return new static($this->getPathname(), $this->flags);
	}

	public function hasChildren(bool $allowLinks = false): bool
	{
		if (!$this->valid() || $this->isDot()) {
			return false;
		}

		$entity = Path::of($this->getPathname())->entity();
		if ($entity->isDir()) {
			return true;
		}

		if (!$allowLinks || !$entity->isLink()) {
			return false;
		}

		$target = $entity->getLinkTarget();
		if ($target === null || $target === '') {
			return false;
		}

		return Path::of($target)->entity()->isDir();
	}
}
