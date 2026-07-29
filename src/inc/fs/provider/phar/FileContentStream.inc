<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\phar;

use raidkon\unified\fs\StatInfo;
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\stream\enums\LockOperation;
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Byte stream over phar file body: буфер в памяти для seek/read/write,
 * сброс в phar через {@see $persist} на {@see flush()} / {@see close()}.
 */
final class FileContentStream implements StreamInterface
{
	private bool $closed = false;

	private bool $dirty = false;

	private string $content;

	private int $position = 0;

	private string $mode;

	private int $readTimeoutSeconds = 0;

	private int $readTimeoutMicroseconds = 0;

	private int $chunkSize = 0;

	private int $readBuffer = 0;

	private int $writeBuffer = 0;

	/** @var (callable(string): bool)|null */
	private readonly ?\Closure $persist;

	/**
	 * @param (callable(string): bool)|null $persist запись тела в phar (null — только буфер)
	 */
	public function __construct(
		string $content,
		string $mode = 'rb',
		private readonly ?string $uri = null,
		?callable $persist = null,
	) {
		$this->mode = $this->normalizeMode($mode);
		$this->content = $this->modeTruncatesOnOpen() ? '' : $content;
		$this->persist = $persist !== null ? $persist(...) : null;
		if (\str_contains($this->mode, 'a')) {
			$this->position = \strlen($this->content);
		}
	}

	/**
	 * @param (callable(string): bool)|null $persist
	 */
	public static function of(string $content, string $mode = 'rb', ?string $uri = null, ?callable $persist = null): self
	{
		return new self($content, $mode, $uri, $persist);
	}

	public function read(int $length): string
	{
		if ($this->isClosed() || !$this->isReadable()) {
			return '';
		}

		if ($length <= 0) {
			$chunk = \substr($this->content, $this->position);
			$this->position = \strlen($this->content);

			return $chunk;
		}

		$chunk = \substr($this->content, $this->position, $length);
		$this->position += \strlen($chunk);

		return $chunk;
	}

	public function write(string $data): int
	{
		if ($this->isClosed() || !$this->isWritable()) {
			return 0;
		}

		$length = \strlen($data);
		if ($length === 0) {
			return 0;
		}

		if (\str_contains($this->mode, 'a')) {
			$this->content .= $data;
			$this->position = \strlen($this->content);
			$this->dirty = true;

			return $length;
		}

		$head = \substr($this->content, 0, $this->position);
		$tailStart = $this->position + $length;
		$tail = $tailStart < \strlen($this->content) ? \substr($this->content, $tailStart) : '';
		$this->content = $head . $data . $tail;
		$this->position += $length;
		$this->dirty = true;

		return $length;
	}

	public function eof(): bool
	{
		return $this->isClosed() || $this->position >= \strlen($this->content);
	}

	public function flush(): void
	{
		$this->persistIfDirty();
	}

	public function seek(int $offset, int $whence = SEEK_SET): int
	{
		if ($this->isClosed() || !$this->isSeekable()) {
			return -1;
		}

		$size = \strlen($this->content);
		$newPosition = match ($whence) {
			SEEK_CUR => $this->position + $offset,
			SEEK_END => $size + $offset,
			default => $offset,
		};

		if ($newPosition < 0) {
			return -1;
		}

		$this->position = $newPosition;

		return $this->position;
	}

	public function tell(): int
	{
		return $this->isClosed() ? 0 : $this->position;
	}

	public function getStat(): ?StatInfoInterface
	{
		if ($this->isClosed()) {
			return null;
		}

		$size = \strlen($this->content);
		$now = \time();

		return new StatInfo(
			dev: 0,
			ino: 0,
			mode: 0o100644,
			nlink: 1,
			uid: 0,
			gid: 0,
			rdev: 0,
			size: $size,
			atime: $now,
			mtime: $now,
			ctime: $now,
			blksize: 4096,
			blocks: (int) \ceil($size / 512),
		);
	}

	public function isReadable(): bool
	{
		return self::modeAllowsRead($this->mode);
	}

	public function isWritable(): bool
	{
		return self::modeAllowsWrite($this->mode);
	}

	public function isSeekable(): bool
	{
		return !$this->isClosed();
	}

	public function isBinary(): bool
	{
		return \str_contains($this->mode, 'b');
	}

	public function getMode(): string
	{
		return $this->mode;
	}

	public function isTimedOut(): bool
	{
		return false;
	}

	public function isBlocking(): bool
	{
		return true;
	}

	public function getUnreadBytes(): int
	{
		if ($this->isClosed()) {
			return 0;
		}

		return \max(0, \strlen($this->content) - $this->position);
	}

	public function isReadableForSelect(): bool
	{
		return $this->isReadable() && !$this->isClosed() && !$this->eof();
	}

	public function isWritableForSelect(): bool
	{
		return $this->isWritable() && !$this->isClosed();
	}

	public function isExceptForSelect(): bool
	{
		return false;
	}

	public function setBlocking(bool $blocking): void
	{
	}

	public function setReadTimeout(int $seconds, int $microseconds = 0): void
	{
		$this->readTimeoutSeconds = $seconds;
		$this->readTimeoutMicroseconds = $microseconds;
	}

	public function setChunkSize(int $size): void
	{
		$this->chunkSize = $size;
	}

	public function setReadBuffer(int $size): void
	{
		$this->readBuffer = $size;
	}

	public function setWriteBuffer(int $size): void
	{
		$this->writeBuffer = $size;
	}

	public function getReadTimeoutSeconds(): int
	{
		return $this->readTimeoutSeconds;
	}

	public function getReadTimeoutMicroseconds(): int
	{
		return $this->readTimeoutMicroseconds;
	}

	public function getChunkSize(): int
	{
		return $this->chunkSize;
	}

	public function getReadBuffer(): int
	{
		return $this->readBuffer;
	}

	public function getWriteBuffer(): int
	{
		return $this->writeBuffer;
	}

	public function supportsLock(): bool
	{
		return false;
	}

	public function lock(LockOperation $operation): bool
	{
		return false;
	}

	public function unlock(): bool
	{
		return false;
	}

	public function isTty(): bool
	{
		return false;
	}

	public function isLocal(): bool
	{
		return true;
	}

	public function getStreamType(): StreamType
	{
		return StreamType::RaidkonUnified;
	}

	public function close(): void
	{
		if ($this->closed) {
			return;
		}

		$this->persistIfDirty();
		$this->closed = true;
	}

	public function isClosed(): bool
	{
		return $this->closed;
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return !$this->isClosed();
	}

	public function getWrapperType(): ?string
	{
		return 'raidkon-unified';
	}

	public function getWrapperData(): mixed
	{
		return null;
	}

	public function getUri(): ?string
	{
		return $this->uri;
	}

	public function getMediaType(): ?string
	{
		return null;
	}

	public function getContent(): string
	{
		return $this->content;
	}

	private function persistIfDirty(): void
	{
		if (!$this->dirty || $this->persist === null) {
			return;
		}

		if (($this->persist)($this->content)) {
			$this->dirty = false;
		}
	}

	private function normalizeMode(string $mode): string
	{
		$mode = \trim($mode);
		if ($mode === '') {
			return 'rb';
		}

		return $mode;
	}

	private function modeTruncatesOnOpen(): bool
	{
		return \str_starts_with($this->mode, 'w') || \str_starts_with($this->mode, 'x');
	}

	private static function modeAllowsRead(string $mode): bool
	{
		return \str_contains($mode, 'r') || \str_contains($mode, '+');
	}

	private static function modeAllowsWrite(string $mode): bool
	{
		return \str_contains($mode, 'w')
			|| \str_contains($mode, 'a')
			|| \str_contains($mode, 'x')
			|| \str_contains($mode, 'c')
			|| \str_contains($mode, '+');
	}
}
