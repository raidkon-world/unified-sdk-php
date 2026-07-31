<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\class_exists(__NAMESPACE__ . '\\ResourceStream', false)) {
	return;
}
use raidkon\unified\fs\interfaces\StatInfoInterface;
use function raidkon\unified\polyfill\fs\statInfoFromArray;
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\polyfill\stream\interfaces\NativeBackedStreamInterface;
use raidkon\unified\polyfill\stream\interfaces\StreamInterface;
use raidkon\unified\stream\enums\LockOperation;

use function raidkon\unified\polyfill\stream\createResource;

/**
 * {@see StreamInterface} над нативным PHP stream resource (pipe, php://memory, …).
 */
final class ResourceStream implements StreamInterface, NativeBackedStreamInterface
{
	private bool $closed = false;

	private int $readTimeoutSeconds = 0;

	private int $readTimeoutMicroseconds = 0;

	private int $chunkSize = 0;

	private int $readBuffer = 0;

	private int $writeBuffer = 0;

	/** Unified resource ({@see createResource()}) для наружного API. */
	private mixed $unifiedResource = null;

	public function __construct(private mixed $rs)
	{
		if (!self::isPhpStreamHandle($rs)) {
			throw new \InvalidArgumentException('ResourceStream requires a PHP stream handle');
		}
	}

	public static function of(mixed $rs): self
	{
		return new self($rs);
	}

	/** Нативный PHP stream handle: classic {@see \resource} или {@see Resource} (PHP 8.4+). */
	public static function isPhpStreamHandle(mixed $handle): bool
	{
		if (\is_resource($handle)) {
			return true;
		}

		return \is_object($handle) && $handle instanceof \Resource;
	}

	// --- BaseStreamInterface ---

	public function getStreamType(): StreamType
	{
		if ($this->isClosed()) {
			return StreamType::Stdio;
		}

		return StreamType::fromMetaString((string) ($this->meta()['stream_type'] ?? '')) ?? StreamType::Stdio;
	}

	public function close(): void
	{
		if ($this->closed) {
			return;
		}

		if (\is_resource($this->unifiedResource)) {
			\fclose($this->unifiedResource);
			$this->unifiedResource = null;
		} elseif (self::isPhpStreamHandle($this->rs)) {
			\fclose($this->rs);
		}
		$this->closed = true;
	}

	public function isClosed(): bool
	{
		return $this->closed
			|| (!\is_resource($this->unifiedResource) && !self::isPhpStreamHandle($this->rs));
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return !$this->isClosed();
	}

	public function getWrapperType(): ?string
	{
		$wrapperType = $this->meta()['wrapper_type'] ?? null;

		return \is_string($wrapperType) ? $wrapperType : null;
	}

	public function getWrapperData(): mixed
	{
		return $this->meta()['wrapper_data'] ?? null;
	}

	public function getUri(): ?string
	{
		$uri = $this->meta()['uri'] ?? null;

		return \is_string($uri) && $uri !== '' ? $uri : null;
	}

	public function getMediaType(): ?string
	{
		$mediaType = $this->meta()['mediatype'] ?? null;

		return \is_string($mediaType) ? $mediaType : null;
	}

	// --- IO ---

	public function read(int $length): string
	{
		if ($this->isClosed()) {
			return '';
		}

		if ($length <= 0) {
			return (string) \stream_get_contents($this->rs);
		}

		$chunk = \fread($this->rs, $length);

		return \is_string($chunk) ? $chunk : '';
	}

	public function write(string $data): int
	{
		if ($this->isClosed()) {
			return 0;
		}

		$written = \fwrite($this->rs, $data);

		return $written === false ? 0 : $written;
	}

	public function eof(): bool
	{
		return $this->isClosed() || \feof($this->rs);
	}

	public function flush(): void
	{
		if (!$this->isClosed()) {
			\fflush($this->rs);
		}
	}

	public function seek(int $offset, int $whence = SEEK_SET): int
	{
		if ($this->isClosed()) {
			return -1;
		}

		if (\fseek($this->rs, $offset, $whence) !== 0) {
			return -1;
		}

		$position = \ftell($this->rs);

		return $position === false ? -1 : (int) $position;
	}

	public function tell(): int
	{
		if ($this->isClosed()) {
			return 0;
		}

		$position = \ftell($this->rs);

		return $position === false ? 0 : (int) $position;
	}

	public function getStat(): ?StatInfoInterface
	{
		if ($this->isClosed()) {
			return null;
		}

		$stat = \fstat($this->rs);
		if ($stat === false) {
			return null;
		}

		return statInfoFromArray($stat);
	}

	// --- mode / capability ---

	public function isReadable(): bool
	{
		return self::modeAllowsRead($this->resourceMode());
	}

	public function isWritable(): bool
	{
		return self::modeAllowsWrite($this->resourceMode());
	}

	public function isSeekable(): bool
	{
		return (bool) ($this->meta()['seekable'] ?? false);
	}

	public function isBinary(): bool
	{
		return \str_contains($this->resourceMode(), 'b');
	}

	public function getMode(): string
	{
		return $this->resourceMode();
	}

	// --- stream_get_meta_data IO fields ---

	public function isTimedOut(): bool
	{
		return (bool) ($this->meta()['timed_out'] ?? false);
	}

	public function isBlocking(): bool
	{
		return (bool) ($this->meta()['blocked'] ?? true);
	}

	public function getUnreadBytes(): int
	{
		return (int) ($this->meta()['unread_bytes'] ?? 0);
	}

	// --- stream_select ---

	public function isReadableForSelect(): bool
	{
		if (!$this->isReadable() || $this->isClosed()) {
			return false;
		}

		if ($this->getUnreadBytes() > 0) {
			return true;
		}

		if ($this->eof()) {
			return false;
		}

		$read = [$this->rs];
		$write = null;
		$except = null;
		$n = @\stream_select($read, $write, $except, 0, 0);

		return $n !== false && $n > 0;
	}

	public function isWritableForSelect(): bool
	{
		return $this->isWritable() && !$this->isClosed();
	}

	public function isExceptForSelect(): bool
	{
		return false;
	}

	// --- stream options ---

	public function setBlocking(bool $blocking): void
	{
		if (!$this->isClosed()) {
			\stream_set_blocking($this->rs, $blocking);
		}
	}

	public function setReadTimeout(int $seconds, int $microseconds = 0): void
	{
		$this->readTimeoutSeconds = $seconds;
		$this->readTimeoutMicroseconds = $microseconds;

		if (!$this->isClosed()) {
			\stream_set_timeout($this->rs, $seconds, $microseconds);
		}
	}

	public function setChunkSize(int $size): void
	{
		$this->chunkSize = $size;

		if (!$this->isClosed()) {
			\stream_set_chunk_size($this->rs, $size);
		}
	}

	public function setReadBuffer(int $size): void
	{
		$this->readBuffer = $size;

		if (!$this->isClosed()) {
			\stream_set_read_buffer($this->rs, $size);
		}
	}

	public function setWriteBuffer(int $size): void
	{
		$this->writeBuffer = $size;

		if (!$this->isClosed()) {
			\stream_set_write_buffer($this->rs, $size);
		}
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

	// --- lock ---

	public function supportsLock(): bool
	{
		return !$this->isClosed() && \stream_supports_lock($this->rs);
	}

	public function lock(LockOperation $operation): bool
	{
		if ($this->isClosed()) {
			return false;
		}

		return \flock($this->rs, self::flockFlags($operation));
	}

	public function unlock(): bool
	{
		if ($this->isClosed()) {
			return false;
		}

		return \flock($this->rs, LOCK_UN);
	}

	// --- TTY / local ---

	public function isTty(): bool
	{
		return !$this->isClosed() && \stream_isatty($this->rs);
	}

	public function isLocal(): bool
	{
		return !$this->isClosed() && \stream_is_local($this->rs);
	}

	// --- NativeBackedStreamInterface ---

	/** @return \resource|null unified resource ({@see createResource()}) */
	public function getNativeResource(): mixed
	{
		if ($this->isClosed()) {
			return null;
		}

		if (\is_resource($this->unifiedResource)) {
			return $this->unifiedResource;
		}

		$this->unifiedResource = createResource(ProxyNativeStream::of($this));

		return \is_resource($this->unifiedResource) ? $this->unifiedResource : null;
	}

	/** Detach without fclose — pipe already closed by userland or proc_close. */
	public function release(): void
	{
		$this->unifiedResource = null;
		$this->closed = true;
	}

	/** @return array<string, mixed> */
	private function meta(): array
	{
		if ($this->isClosed()) {
			return [];
		}

		return \stream_get_meta_data($this->rs);
	}

	private function resourceMode(): string
	{
		return (string) ($this->meta()['mode'] ?? 'rb');
	}

	private static function flockFlags(LockOperation $operation): int
	{
		return match ($operation) {
			LockOperation::Shared => LOCK_SH,
			LockOperation::Exclusive => LOCK_EX,
			LockOperation::SharedNonBlocking => LOCK_SH | LOCK_NB,
			LockOperation::ExclusiveNonBlocking => LOCK_EX | LOCK_NB,
		};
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
