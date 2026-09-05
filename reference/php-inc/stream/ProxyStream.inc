<?php
declare(strict_types=1);

namespace raidkon\unified\stream;


if (\class_exists(__NAMESPACE__ . '\\ProxyStream', false)) {
	return;
}
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\stream\enums\LockOperation;
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Прокси над {@see StreamInterface} с перехватом read/write.
 */
class ProxyStream implements StreamInterface
{
	private bool $closed = false;

	/** @var callable(string, callable(string): int): int|null */
	protected $onWrite = null;

	/** @var callable(int, callable(int): string): string|null */
	protected $onRead = null;

	/** @var (callable(): void)|null */
	protected $onClose = null;

	protected StreamInterface $rs;

	public function __construct(StreamInterface $rs)
	{
		$this->rs = $rs;
	}

	public static function createWrite(StreamInterface $rs, callable $callBack): StreamInterface
	{
		$proxy = new self($rs);
		$proxy->overrideOnWrite($callBack);

		return $proxy;
	}

	public static function createRead(StreamInterface $rs, callable $callBack): StreamInterface
	{
		$proxy = new self($rs);
		$proxy->overrideOnRead($callBack);

		return $proxy;
	}

	public static function of(StreamInterface $res): static
	{
		return new self($res);
	}

	public function getInnerStream(): StreamInterface
	{
		return $this->rs;
	}

	public function getStreamType(): StreamType
	{
		return $this->rs->getStreamType();
	}

	/**
	 * @param callable(string, callable(string): int): int $callBack
	 */
	public function overrideOnWrite(callable $callBack): void
	{
		$this->onWrite = $callBack;
	}

	/**
	 * @param callable(int, callable(int): string): string $callBack
	 */
	public function overrideOnRead(callable $callBack): void
	{
		$this->onRead = $callBack;
	}

	/** @param callable(): void $callBack */
	public function overrideOnClose(callable $callBack): void
	{
		$this->onClose = $callBack;
	}

	public function close(): void
	{
		if ($this->closed) {
			return;
		}

		if ($this->onClose !== null) {
			($this->onClose)();
		}

		$this->closed = true;

		if (!$this->rs->isClosed()) {
			$this->rs->close();
		}
	}

	public function isClosed(): bool
	{
		return $this->closed || $this->rs->isClosed();
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return !$this->isClosed();
	}

	public function getUri(): ?string
	{
		return $this->rs->getUri();
	}

	public function read(int $length): string
	{
		if ($this->onRead !== null) {
			return ($this->onRead)($length, $this->readInner(...));
		}

		return $this->readInner($length);
	}

	public function write(string $data): int
	{
		if ($this->onWrite !== null) {
			$inputLen = \strlen($data);
			if ($inputLen === 0) {
				return 0;
			}

			$backingWritten = ($this->onWrite)($data, $this->writeInner(...));
			if ($backingWritten <= 0) {
				return 0;
			}

			if ($backingWritten < $inputLen) {
				throw new \RuntimeException('ProxyStream writeInner returned less bytes than expected');
			}

			// Hook may expand payload (stdin inject); stream_ops must report input bytes consumed.
			return $inputLen;
		}

		return $this->writeInner($data);
	}

	public function eof(): bool
	{
		if ($this->closed) {
			return true;
		}

		return $this->rs->eof();
	}

	public function flush(): void
	{
		if ($this->closed) {
			return;
		}

		$this->rs->flush();
	}

	public function seek(int $offset, int $whence = SEEK_SET): int
	{
		if ($this->closed) {
			return -1;
		}

		return $this->rs->seek($offset, $whence);
	}

	public function tell(): int
	{
		if ($this->closed) {
			return 0;
		}

		return $this->rs->tell();
	}

	public function getStat(): ?StatInfoInterface
	{
		if ($this->closed) {
			return null;
		}

		return $this->rs->getStat();
	}

	public function isReadable(): bool
	{
		return $this->rs->isReadable();
	}

	public function isWritable(): bool
	{
		return $this->rs->isWritable();
	}

	public function isSeekable(): bool
	{
		return $this->rs->isSeekable();
	}

	public function isBinary(): bool
	{
		return $this->rs->isBinary();
	}

	public function isTimedOut(): bool
	{
		return $this->rs->isTimedOut();
	}

	public function isBlocking(): bool
	{
		return $this->rs->isBlocking();
	}

	public function getUnreadBytes(): int
	{
		return $this->rs->getUnreadBytes();
	}

	public function isReadableForSelect(): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->isReadableForSelect();
	}

	public function isWritableForSelect(): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->isWritableForSelect();
	}

	public function isExceptForSelect(): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->isExceptForSelect();
	}

	public function setBlocking(bool $blocking): void
	{
		if ($this->closed) {
			return;
		}

		$this->rs->setBlocking($blocking);
	}

	public function setReadTimeout(int $seconds, int $microseconds = 0): void
	{
		if ($this->closed) {
			return;
		}

		$this->rs->setReadTimeout($seconds, $microseconds);
	}

	public function setChunkSize(int $size): void
	{
		if ($this->closed) {
			return;
		}

		$this->rs->setChunkSize($size);
	}

	public function setReadBuffer(int $size): void
	{
		if ($this->closed) {
			return;
		}

		$this->rs->setReadBuffer($size);
	}

	public function setWriteBuffer(int $size): void
	{
		if ($this->closed) {
			return;
		}

		$this->rs->setWriteBuffer($size);
	}

	public function getReadTimeoutSeconds(): int
	{
		return $this->rs->getReadTimeoutSeconds();
	}

	public function getReadTimeoutMicroseconds(): int
	{
		return $this->rs->getReadTimeoutMicroseconds();
	}

	public function getChunkSize(): int
	{
		return $this->rs->getChunkSize();
	}

	public function getReadBuffer(): int
	{
		return $this->rs->getReadBuffer();
	}

	public function getWriteBuffer(): int
	{
		return $this->rs->getWriteBuffer();
	}

	public function supportsLock(): bool
	{
		return $this->rs->supportsLock();
	}

	public function lock(LockOperation $operation): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->lock($operation);
	}

	public function unlock(): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->unlock();
	}

	public function isTty(): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->isTty();
	}

	public function isLocal(): bool
	{
		if ($this->closed) {
			return false;
		}

		return $this->rs->isLocal();
	}

	private function readInner(int $length): string
	{
		if ($this->closed) {
			return '';
		}

		if ($length <= 0) {
			$chunks = [];
			while (!$this->rs->eof()) {
				$chunk = $this->rs->read(8192);
				if ($chunk === '') {
					break;
				}
				$chunks[] = $chunk;
			}

			return \implode('', $chunks);
		}

		return $this->rs->read($length);
	}

	private function writeInner(string $data): int
	{
		if ($this->closed) {
			return 0;
		}

		return $this->rs->write($data);
	}
}
