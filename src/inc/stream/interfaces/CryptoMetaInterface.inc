<?php
declare(strict_types=1);

namespace raidkon\unified\stream\interfaces;

/**
 * TLS/crypto metadata потока — аналог {@see stream_get_meta_data()} {@code crypto}.
 */
interface CryptoMetaInterface
{
	public function getProtocol(): string;

	public function getCipherName(): string;

	public function getCipherBits(): int;

	public function getCipherVersion(): string;
}
