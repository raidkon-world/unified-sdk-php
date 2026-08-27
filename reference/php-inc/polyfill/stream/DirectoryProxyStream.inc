<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\class_exists(__NAMESPACE__ . '\\DirectoryProxyStream', false)) {
	return;
}
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\polyfill\stream\interfaces\DirectoryStreamInterface;

/**
 * Прокси над {@see DirectoryStreamInterface}.
 */
final class DirectoryProxyStream implements DirectoryStreamInterface
{
	public function __construct(private readonly DirectoryStreamInterface $directory)
	{
	}

	public static function of(DirectoryStreamInterface $directory): self
	{
		return new self($directory);
	}

	public function getStreamType(): StreamType
	{
		return $this->directory->getStreamType();
	}

	public function close(): void
	{
		$this->directory->close();
	}

	public function isClosed(): bool
	{
		return $this->directory->isClosed();
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return $this->directory->shouldCloseHandlerWhenResourceCloses();
	}

	public function getWrapperType(): ?string
	{
		return $this->directory->getWrapperType();
	}

	public function getWrapperData(): mixed
	{
		return $this->directory->getWrapperData();
	}

	public function getUri(): ?string
	{
		return $this->directory->getUri();
	}

	public function getMediaType(): ?string
	{
		return $this->directory->getMediaType();
	}

	public function readEntry(): string|false
	{
		return $this->directory->readEntry();
	}

	public function rewindDirectory(): void
	{
		$this->directory->rewindDirectory();
	}

	public function eof(): bool
	{
		return $this->directory->eof();
	}
}
