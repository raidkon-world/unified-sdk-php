<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream\interfaces;


if (\interface_exists(__NAMESPACE__ . '\\BaseStreamInterface', false)) {
	return;
}
use raidkon\unified\polyfill\stream\enums\StreamType;

/**
 * Общий контракт любого stream handler в unified API.
 */
interface BaseStreamInterface
{
	/** {@see stream_get_meta_data()} {@code stream_type}. */
	public function getStreamType(): StreamType;

	/** Закрытие потока. */
	public function close(): void;

	/** Закрыт ли поток с точки зрения handler. */
	public function isClosed(): bool;

	/**
	 * Вызывать ли {@see close()} на handler при {@see fclose()} resource.
	 *
	 * Аналог {@code PHP_STREAM_FLAG_NO_CLOSE} при {@code false}.
	 */
	public function shouldCloseHandlerWhenResourceCloses(): bool;

	/** {@see stream_get_meta_data()} {@code wrapper_type}. */
	public function getWrapperType(): ?string;

	/** {@see stream_get_meta_data()} {@code wrapper_data}. */
	public function getWrapperData(): mixed;

	/** {@see stream_get_meta_data()} {@code uri}. */
	public function getUri(): ?string;

	/** {@see stream_get_meta_data()} {@code mediatype} (если есть). */
	public function getMediaType(): ?string;
}
