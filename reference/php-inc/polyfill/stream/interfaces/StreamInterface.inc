<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream\interfaces;


if (\interface_exists(__NAMESPACE__ . '\\StreamInterface', false)) {
	return;
}
use raidkon\unified\stream\interfaces\StreamInterface as CoreStreamInterface;

/**
 * Polyfill byte-stream: metadata ({@see BaseStreamInterface}) + IO contract ({@see CoreStreamInterface}).
 */
interface StreamInterface extends BaseStreamInterface, CoreStreamInterface
{
	/** Полная mode-строка как в {@see stream_get_meta_data()} ({@code r}, {@code w}, {@code r+b}, …). */
	public function getMode(): string;
}
