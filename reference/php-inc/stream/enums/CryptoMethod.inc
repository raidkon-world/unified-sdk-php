<?php
declare(strict_types=1);

namespace raidkon\unified\stream\enums;


if (\enum_exists(__NAMESPACE__ . '\\CryptoMethod', false)) {
	return;
}
/**
 * Метод TLS для {@see \raidkon\unified\stream\interfaces\SocketStreamInterface::enableCrypto()}.
 *
 * Значения unified API; маппинг на {@code STREAM_CRYPTO_METHOD_*} — в реализации / C-слое.
 */
enum CryptoMethod: string
{
	case TlsClient = 'tls_client';
	case TlsServer = 'tls_server';
	case TlsAnyClient = 'tls_any_client';
	case TlsAnyServer = 'tls_any_server';
	case TlsV12Client = 'tls_v1_2_client';
	case TlsV12Server = 'tls_v1_2_server';
	case TlsV13Client = 'tls_v1_3_client';
	case TlsV13Server = 'tls_v1_3_server';
}
