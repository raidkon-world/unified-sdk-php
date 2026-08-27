<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream\interfaces;


if (\interface_exists(__NAMESPACE__ . '\\DirectoryStreamInterface', false)) {
	return;
}
use raidkon\unified\polyfill\stream\enums\StreamType;

/**
 * Каталог: {@see opendir()} / {@see readdir()} / {@see rewinddir()} / {@see closedir()}.
 *
 * {@see getStreamType()} — {@see StreamType::Directory}.
 */
interface DirectoryStreamInterface extends BaseStreamInterface
{
	/**
	 * Следующая запись каталога (как {@see readdir()}).
	 *
	 * @return string|false имя записи или {@code false} при EOF
	 */
	public function readEntry(): string|false;

	/** Сброс итерации каталога (как {@see rewinddir()}). */
	public function rewindDirectory(): void;

	/** Исчерпан ли список записей. */
	public function eof(): bool;
}
