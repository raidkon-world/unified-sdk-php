<?php
declare(strict_types=1);

namespace raidkon\unified\stream\interfaces;


if (\interface_exists(__NAMESPACE__ . '\\StreamInterface', false)) {
	return;
}
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\stream\enums\LockOperation;
use raidkon\unified\polyfill\stream\enums\StreamType;

/**
 * Byte-stream handler: fread/fwrite, опции, select и metadata.
 *
 * {@see getStreamType()} — {@see StreamType::Stdio}, {@see StreamType::Process},
 * {@see StreamType::Memory}, {@see StreamType::Temp}, {@see StreamType::Input},
 * {@see StreamType::Output} или {@see StreamType::RaidkonUnified}.
 */
interface StreamInterface
{
	/** Закрытие потока. */
	public function close(): void;

	/** Закрыт ли поток с точки зрения handler. */
	public function isClosed(): bool;

	/** {@see stream_get_meta_data()} {@code uri}. */
	public function getUri(): ?string;

	// --- IO (fread / fwrite / fclose / feof / fflush / fseek / ftell) ---

	/**
	 * Чтение до {@var $length} байт; пустая строка при EOF или закрытом потоке.
	 *
	 * @param int $length максимум байт (как у {@see fread()})
	 */
	public function read(int $length): string;

	/**
	 * Запись данных; число записанных байт (как у {@see fwrite()}).
	 */
	public function write(string $data): int;

	/** EOF с точки зрения читателя. */
	public function eof(): bool;

	/** Сброс буферов записи. */
	public function flush(): void;

	/**
	 * Позиционирование; для не-seekable потоков — вернуть -1.
	 *
	 * @return int новая позиция или -1 при ошибке
	 */
	public function seek(int $offset, int $whence = SEEK_SET): int;

	/** Текущая позиция; для не-seekable — 0. */
	public function tell(): int;

	/** {@see fstat()} на открытом потоке (метаданные backing handle). */
	public function getStat(): ?StatInfoInterface;

	// --- Режим потока (mode / capability) ---

	/** Допускает ли поток чтение (аналог mode с {@code r} / {@code +}). */
	public function isReadable(): bool;

	/** Допускает ли поток запись (аналог mode с {@code w} / {@code a} / {@code +}). */
	public function isWritable(): bool;

	/** Поддерживается ли {@see seek()} / {@see rewind()}. */
	public function isSeekable(): bool;

	/** Бинарный режим ({@code b} в mode). */
	public function isBinary(): bool;

	// --- {@see stream_get_meta_data()} — IO-поля (C собирает массив) ---

	/** {@see stream_get_meta_data()} {@code timed_out}. */
	public function isTimedOut(): bool;

	/** {@see stream_get_meta_data()} {@code blocked}. */
	public function isBlocking(): bool;

	/** {@see stream_get_meta_data()} {@code unread_bytes}. */
	public function getUnreadBytes(): int;

	// --- {@see stream_select()} — готовность с точки зрения handler, не сырого fd ---

	/**
	 * Готов ли поток к чтению для {@see stream_select()} / {@see fread()}.
	 *
	 * При onRead/hook может отличаться от наличия байт на backing fd.
	 */
	public function isReadableForSelect(): bool;

	/** Готов ли поток к записи для {@see stream_select()} / {@see fwrite()}. */
	public function isWritableForSelect(): bool;

	/** Исключительное состояние для третьего массива {@see stream_select()}. */
	public function isExceptForSelect(): bool;

	// --- Опции потока ({@see stream_set_*()}) — setter + getter ---

	/** {@see stream_set_blocking()} */
	public function setBlocking(bool $blocking): void;

	/**
	 * {@see stream_set_timeout()}
	 *
	 * @param int $seconds      секунды
	 * @param int $microseconds микросекунды
	 */
	public function setReadTimeout(int $seconds, int $microseconds = 0): void;

	/** {@see stream_set_chunk_size()} */
	public function setChunkSize(int $size): void;

	/** {@see stream_set_read_buffer()} */
	public function setReadBuffer(int $size): void;

	/** {@see stream_set_write_buffer()} */
	public function setWriteBuffer(int $size): void;

	/** Текущий read timeout — секунды (как у {@see stream_set_timeout()}). */
	public function getReadTimeoutSeconds(): int;

	/** Текущий read timeout — микросекунды. */
	public function getReadTimeoutMicroseconds(): int;

	/** {@see stream_set_chunk_size()} — текущее значение. */
	public function getChunkSize(): int;

	/** {@see stream_set_read_buffer()} — текущий размер. */
	public function getReadBuffer(): int;

	/** {@see stream_set_write_buffer()} — текущий размер. */
	public function getWriteBuffer(): int;

	// --- Lock ({@see stream_supports_lock()}, {@see flock()}) ---

	/** {@see stream_supports_lock()} */
	public function supportsLock(): bool;

	/**
	 * {@see flock()} на resource.
	 */
	public function lock(LockOperation $operation): bool;

	/** {@see flock()} с {@code LOCK_UN}. */
	public function unlock(): bool;

	// --- TTY / local ---

	/** {@see stream_isatty()} */
	public function isTty(): bool;

	/** {@see stream_is_local()} */
	public function isLocal(): bool;
}
