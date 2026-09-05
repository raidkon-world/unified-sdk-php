<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\class_exists(__NAMESPACE__ . '\\ProxyNativeStream', false)) {
	return;
}
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\polyfill\stream\interfaces\NativeBackedStreamInterface;
use raidkon\unified\polyfill\stream\interfaces\StreamInterface as PolyfillStreamInterface;
use raidkon\unified\stream\enums\LockOperation;
use raidkon\unified\stream\interfaces\StreamInterface as CoreStreamInterface;

use function raidkon\unified\polyfill\stream\createResource;

/**
 * Polyfill-обёртка над {@see CoreStreamInterface} для {@see createResource()} и C {@see stream_ops}.
 */
final class ProxyNativeStream implements PolyfillStreamInterface, NativeBackedStreamInterface
{
	public function __construct(private readonly CoreStreamInterface $stream)
	{
	}

	public static function of(CoreStreamInterface $stream): self
	{
		return new self($stream);
	}

	// --- BaseStreamInterface ---

	public function getStreamType(): StreamType
	{
		$meta = $this->polyfillStream();

		return $meta !== null ? $meta->getStreamType() : StreamType::RaidkonUnified;
	}

	public function close(): void
	{
		$this->stream->close();
	}

	public function isClosed(): bool
	{
		return $this->stream->isClosed();
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		$meta = $this->polyfillStream();
		if ($meta !== null) {
			return $meta->shouldCloseHandlerWhenResourceCloses();
		}

		if (\method_exists($this->stream, 'shouldCloseHandlerWhenResourceCloses')) {
			return $this->stream->shouldCloseHandlerWhenResourceCloses();
		}

		return !$this->isClosed();
	}

	public function getWrapperType(): ?string
	{
		$meta = $this->polyfillStream();

		return $meta !== null ? $meta->getWrapperType() : 'raidkon unified';
	}

	public function getWrapperData(): mixed
	{
		$meta = $this->polyfillStream();

		return $meta !== null ? $meta->getWrapperData() : $this->stream;
	}

	public function getUri(): ?string
	{
		return $this->stream->getUri();
	}

	public function getMediaType(): ?string
	{
		$meta = $this->polyfillStream();

		return $meta?->getMediaType();
	}

	public function getMode(): string
	{
		$meta = $this->polyfillStream();

		return $meta !== null ? $meta->getMode() : $this->modeFromCapabilities();
	}

	// --- Core IO ---

	public function read(int $length): string
	{
		return $this->stream->read($length);
	}

	public function write(string $data): int
	{
		return $this->stream->write($data);
	}

	public function eof(): bool
	{
		return $this->stream->eof();
	}

	public function flush(): void
	{
		$this->stream->flush();
	}

	public function seek(int $offset, int $whence = SEEK_SET): int
	{
		return $this->stream->seek($offset, $whence);
	}

	public function tell(): int
	{
		return $this->stream->tell();
	}

	public function getStat(): ?StatInfoInterface
	{
		return $this->stream->getStat();
	}

	public function isReadable(): bool
	{
		return $this->stream->isReadable();
	}

	public function isWritable(): bool
	{
		return $this->stream->isWritable();
	}

	public function isSeekable(): bool
	{
		return $this->stream->isSeekable();
	}

	public function isBinary(): bool
	{
		return $this->stream->isBinary();
	}

	public function isTimedOut(): bool
	{
		return $this->stream->isTimedOut();
	}

	public function isBlocking(): bool
	{
		return $this->stream->isBlocking();
	}

	public function getUnreadBytes(): int
	{
		return $this->stream->getUnreadBytes();
	}

	public function isReadableForSelect(): bool
	{
		return $this->stream->isReadableForSelect();
	}

	public function isWritableForSelect(): bool
	{
		return $this->stream->isWritableForSelect();
	}

	public function isExceptForSelect(): bool
	{
		return $this->stream->isExceptForSelect();
	}

	public function setBlocking(bool $blocking): void
	{
		$this->stream->setBlocking($blocking);
	}

	public function setReadTimeout(int $seconds, int $microseconds = 0): void
	{
		$this->stream->setReadTimeout($seconds, $microseconds);
	}

	public function setChunkSize(int $size): void
	{
		$this->stream->setChunkSize($size);
	}

	public function setReadBuffer(int $size): void
	{
		$this->stream->setReadBuffer($size);
	}

	public function setWriteBuffer(int $size): void
	{
		$this->stream->setWriteBuffer($size);
	}

	public function getReadTimeoutSeconds(): int
	{
		return $this->stream->getReadTimeoutSeconds();
	}

	public function getReadTimeoutMicroseconds(): int
	{
		return $this->stream->getReadTimeoutMicroseconds();
	}

	public function getChunkSize(): int
	{
		return $this->stream->getChunkSize();
	}

	public function getReadBuffer(): int
	{
		return $this->stream->getReadBuffer();
	}

	public function getWriteBuffer(): int
	{
		return $this->stream->getWriteBuffer();
	}

	public function supportsLock(): bool
	{
		return $this->stream->supportsLock();
	}

	public function lock(LockOperation $operation): bool
	{
		return $this->stream->lock($operation);
	}

	public function unlock(): bool
	{
		return $this->stream->unlock();
	}

	public function isTty(): bool
	{
		return $this->stream->isTty();
	}

	public function isLocal(): bool
	{
		return $this->stream->isLocal();
	}

	// --- NativeBackedStreamInterface ---

	public function getNativeResource(): mixed
	{
		if ($this->stream instanceof ResourceStream) {
			return $this->stream->getNativeResource();
		}

		return createResource($this);
	}

	private function polyfillStream(): ?PolyfillStreamInterface
	{
		return $this->stream instanceof PolyfillStreamInterface ? $this->stream : null;
	}

	private function modeFromCapabilities(): string
	{
		$readable = $this->stream->isReadable();
		$writable = $this->stream->isWritable();

		if ($readable && $writable) {
			$mode = 'r+';
		} elseif ($writable) {
			$mode = 'w';
		} else {
			$mode = 'r';
		}

		if ($this->stream->isBinary()) {
			$mode .= 'b';
		}

		return $mode;
	}
}
