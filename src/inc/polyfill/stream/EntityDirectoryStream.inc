<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\class_exists(__NAMESPACE__ . '\\EntityDirectoryStream', false)) {
	return;
}
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\polyfill\stream\interfaces\DirectoryStreamInterface;

use function raidkon\unified\polyfill\fs\spl_dir_entries;

/**
 * {@see DirectoryStreamInterface} над listing каталога unified FS ({@see opendir()} / {@see readdir()}).
 */
final class EntityDirectoryStream implements DirectoryStreamInterface
{
	/** @var array<string, true> */
	private static array $invalidatedPaths = [];

	private bool $closed = false;

	private int $position = 0;

	/** @var list<string>|null */
	private ?array $entries = null;

	public function __construct(private readonly PathInterface $path)
	{
	}

	public static function invalidateForPathChange(string $path): void
	{
		$path = \rtrim($path, '/');
		self::$invalidatedPaths[$path] = true;
		$parent = \dirname($path);
		if ($parent !== '.' && $parent !== $path) {
			self::$invalidatedPaths[\rtrim($parent, '/')] = true;
		}
	}

	public function getStreamType(): StreamType
	{
		return StreamType::Directory;
	}

	public function close(): void
	{
		$this->closed = true;
		$this->entries = null;
	}

	public function isClosed(): bool
	{
		return $this->closed;
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return true;
	}

	public function getWrapperType(): ?string
	{
		return 'raidkon unified';
	}

	public function getWrapperData(): mixed
	{
		return null;
	}

	public function getUri(): ?string
	{
		return $this->path->getPath();
	}

	public function getMediaType(): ?string
	{
		return null;
	}

	public function readEntry(): string|false
	{
		if ($this->isClosed()) {
			return false;
		}

		$this->ensureEntries();
		if ($this->entries === null || $this->position >= \count($this->entries)) {
			return false;
		}

		return $this->entries[$this->position++];
	}

	public function rewindDirectory(): void
	{
		if ($this->isClosed()) {
			return;
		}

		$this->position = 0;
	}

	public function eof(): bool
	{
		if ($this->isClosed()) {
			return true;
		}

		$this->ensureEntries();

		return $this->entries === null || $this->position >= \count($this->entries);
	}

	private function ensureEntries(): void
	{
		$canonical = $this->path->getPath();
		if ($this->entries !== null && !isset(self::$invalidatedPaths[$canonical])) {
			return;
		}

		unset(self::$invalidatedPaths[$canonical]);
		$this->entries = spl_dir_entries($canonical);
		if ($this->position > \count($this->entries)) {
			$this->position = 0;
		}
	}
}
