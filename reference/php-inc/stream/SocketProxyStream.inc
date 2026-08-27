<?php
declare(strict_types=1);

namespace raidkon\unified\stream;


if (\class_exists(__NAMESPACE__ . '\\SocketProxyStream', false)) {
	return;
}
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\stream\enums\CryptoMethod;
use raidkon\unified\stream\interfaces\CryptoMetaInterface;
use raidkon\unified\stream\interfaces\SocketStreamInterface;

/**
 * Прокси над {@see SocketStreamInterface} с перехватом read/write.
 */
final class SocketProxyStream extends ProxyStream implements SocketStreamInterface
{
	public function __construct(private readonly SocketStreamInterface $socket)
	{
		parent::__construct($socket);
	}

	public static function ofSocket(SocketStreamInterface $stream): self
	{
		return new self($stream);
	}

	public function getStreamType(): StreamType
	{
		return $this->socket->getStreamType();
	}

	public function getCryptoMeta(): ?CryptoMetaInterface
	{
		return $this->socket->getCryptoMeta();
	}

	public function isCryptoEnabled(): bool
	{
		return $this->socket->isCryptoEnabled();
	}

	public function enableCrypto(bool $enable, ?CryptoMethod $method = null): bool
	{
		return $this->socket->enableCrypto($enable, $method);
	}
}
