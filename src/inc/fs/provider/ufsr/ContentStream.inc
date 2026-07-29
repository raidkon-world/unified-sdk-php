<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

use raidkon\unified\fs\StatInfo;
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\stream\enums\LockOperation;
use raidkon\unified\stream\interfaces\StreamInterface;

final class ContentStream implements StreamInterface
{
	private int $position = 0;
	private int $size;
	private string $writeBufferData = '';
	private bool $closed = false;
	private int $readTimeoutSeconds = 0;
	private int $readTimeoutMicroseconds = 0;
	private int $chunkSize = 0;
	private int $readBuffer = 0;
	private int $writeBuffer = 0;
	private ?string $backingCache = null;

	/** @var callable(int,int):string */
	private $readRange;

	/** @var null|callable(string):bool */
	private $persist;

	/** @var null|callable(string):bool */
	private $persistAppend;

	public function __construct(
		int $size,
		private readonly string $mode,
		private readonly string $uri,
		callable $readRange,
		?callable $persist = null,
		?callable $persistAppend = null,
	) {
		$this->size = $size;
		$this->readRange = $readRange;
		$this->persist = $persist;
		$this->persistAppend = $persistAppend;
		if (self::modeTruncatesOnOpen($mode)) {
			$this->size = 0;
			$this->writeBufferData = '';
		}
	}

	public static function readOnly(
		int $size,
		callable $readRange,
		string $mode,
		string $uri,
	): self {
		return new self($size, $mode, $uri, $readRange);
	}

	public static function readWrite(
		int $size,
		callable $readRange,
		string $mode,
		string $uri,
		callable $persist,
		?callable $persistAppend = null,
	): self {
		$stream = new self($size, $mode, $uri, $readRange, $persist, $persistAppend);
		if (!self::modeTruncatesOnOpen($mode) && $size > 0) {
			$stream->writeBufferData = $readRange(0, $size);
		}

		return $stream;
	}

	public static function of(
		string $initial,
		string $mode,
		string $uri,
		?callable $persist = null,
	): self {
		$persist ??= static fn (string $_payload): bool => true;
		$state = new \stdClass();
		$state->data = $initial;
		$readRange = static function (int $offset, int $length) use ($state): string {
			if ($length <= 0) {
				$length = \strlen($state->data) - $offset;
			}

			return \substr($state->data, $offset, $length);
		};
		$persistFn = static function (string $payload) use ($persist, $state): bool {
			$state->data = $payload;

			return $persist($payload);
		};
		$stream = new self(\strlen($initial), $mode, $uri, $readRange, $persistFn);
		$stream->writeBufferData = $initial;
		$stream->size = \strlen($initial);
		$stream->position = \str_contains($mode, 'a') ? \strlen($initial) : 0;

		return $stream;
	}

	public static function isReadOnlyMode(string $mode): bool
	{
		return !\str_contains($mode, '+') && !\str_contains($mode, 'w') && !\str_contains($mode, 'a') && !\str_contains($mode, 'x');
	}

	public static function modeTruncatesOnOpen(string $mode): bool
	{
		return \str_contains($mode, 'w') && !\str_contains($mode, 'a');
	}

	public function read(int $length): string
	{
		if ($this->closed || $this->position >= $this->size) {
			return '';
		}
		if ($length <= 0) {
			$length = $this->size - $this->position;
		}
		if ($this->backingCache !== null) {
			$data = \substr($this->backingCache, $this->position, $length);
		} else {
			$data = ($this->readRange)($this->position, $length);
		}
		$this->position += \strlen($data);

		return $data;
	}

	public static function backing(
		int $size,
		callable $readRange,
		string $mode,
		string $uri,
		?callable $persist = null,
		?callable $persistAppend = null,
	): self {
		return new self($size, $mode, $uri, $readRange, $persist, $persistAppend);
	}

	public function write(string $data): int
	{
		if ($this->closed) {
			return 0;
		}
		if ($this->persistAppend !== null && \str_contains($this->mode, 'a')) {
			$ok = ($this->persistAppend)($data);

			return $ok ? \strlen($data) : 0;
		}
		if ($this->persist === null) {
			return 0;
		}
		$head = \substr($this->writeBufferData, 0, $this->position);
		$tail = \substr($this->writeBufferData, $this->position + \strlen($data));
		$this->writeBufferData = $head . $data . $tail;
		$this->size = \strlen($this->writeBufferData);
		$this->position += \strlen($data);
		if (($this->persist)($this->writeBufferData) === false) {
			return 0;
		}

		return \strlen($data);
	}

	public function eof(): bool
	{
		return $this->closed || $this->position >= $this->size;
	}

	public function flush(): void
	{
	}

	public function seek(int $offset, int $whence = SEEK_SET): int
	{
		$this->position = match ($whence) {
			SEEK_CUR => $this->position + $offset,
			SEEK_END => $this->size + $offset,
			default => $offset,
		};
		if ($this->position < 0) {
			$this->position = 0;
		}
		//if ($this->persist === null && $this->backingCache === null && $this->size > 0) {
		//	$this->backingCache = ($this->readRange)(0, $this->size);
		//}

		return $this->position;
	}

	public function tell(): int
	{
		return $this->position;
	}

	public function getStat(): ?StatInfoInterface
	{
		if ($this->closed) {
			return null;
		}

		return new StatInfo(0, 0, 0o100000 | 0o644, 1, 0, 0, 0, $this->size, 0, 0, 0, 4096, (int) \ceil($this->size / 512));
	}

	public function close(): void
	{
		$this->closed = true;
	}

	public function isClosed(): bool
	{
		return $this->closed;
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return !$this->closed;
	}

	public function isReadable(): bool
	{
		return \str_contains($this->mode, 'r') || \str_contains($this->mode, '+');
	}

	public function isWritable(): bool
	{
		return $this->persist !== null || $this->persistAppend !== null;
	}

	public function isSeekable(): bool
	{
		return true;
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
		return \max(0, $this->size - $this->position);
	}

	public function isReadableForSelect(): bool
	{
		return $this->isReadable() && !$this->eof();
	}

	public function isWritableForSelect(): bool
	{
		return $this->isWritable() && !$this->closed;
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

	public function getWrapperType(): ?string
	{
		return 'raidkon.unified';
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
}
