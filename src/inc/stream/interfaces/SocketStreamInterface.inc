<?php
declare(strict_types=1);

namespace raidkon\unified\stream\interfaces;


if (\interface_exists(__NAMESPACE__ . '\\SocketStreamInterface', false)) {
	return;
}
use raidkon\unified\polyfill\stream\enums\StreamType;
use raidkon\unified\stream\enums\CryptoMethod;

/**
 * Сетевой byte-stream: {@see stream_socket_client()} / TLS.
 *
 * {@see getStreamType()} — {@see StreamType::TcpSocket}, {@see StreamType::UdpSocket}
 * или {@see StreamType::TcpSocketSsl}.
 */
interface SocketStreamInterface extends StreamInterface
{
	/**
	 * {@see stream_get_meta_data()} {@code crypto} для TLS-потоков.
	 */
	public function getCryptoMeta(): ?CryptoMetaInterface;

	/** Включено ли шифрование ({@see stream_socket_enable_crypto()}). */
	public function isCryptoEnabled(): bool;

	/**
	 * {@see stream_socket_enable_crypto()}.
	 */
	public function enableCrypto(bool $enable, ?CryptoMethod $method = null): bool;
}
