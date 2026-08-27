<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\Path;

class DirectoryIterator extends \DirectoryIterator
{
	use SplIteratorBasenameTrait;
	use SplIteratorEntryMetaTrait;

	private string $path;

	/** @var list<string> */
	private array $entries;

	private int $position = 0;

	public function __construct(string $path)
	{
		$this->path = spl_path($path);
		if (!Path::of($this->path)->entity()->isDir()) {
			throw new \UnexpectedValueException(
				\sprintf('Cannot open directory: %s', $path),
			);
		}

		$this->entries = spl_dir_entries($this->path);

		// Нативный DirectoryIterator открывает путь через opendir в C — для mount вне диска используем cwd.
		parent::__construct('.');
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

	public function key(): int
	{
		return $this->position;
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

	public function current(): self
	{
		// Как нативный DirectoryIterator: foreach отдаёт итератор, isDot() читает имя из entries.
		return $this;
	}
}
