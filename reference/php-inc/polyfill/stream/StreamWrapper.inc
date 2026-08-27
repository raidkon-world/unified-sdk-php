<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\class_exists(__NAMESPACE__ . '\\StreamWrapper', false)) {
	return;
}
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * User-space wrapper для схемы {@code raidkonunified://}.
 *
 * Handler передаётся через stream context:
 * {@code stream_context_create(['raidkonunified' => ['handler' => $stream]])}
 */
final class StreamWrapper
{
	/** @var \resource|null устанавливается движком для {@see stream_context_get_options()} */
	public $context;

	private StreamInterface $handler;

	public function stream_open(string $path, string $mode, int $options, ?string &$opened_path): bool
	{
		$handler = $this->contextOptions()['handler'];
		if (!$handler instanceof StreamInterface) {
			return false;
		}

		$this->handler = $handler;

		return true;
	}

	public function stream_read(int $count): string
	{
		return $this->handler->read($count);
	}

	public function stream_write(string $data): int
	{
		return $this->handler->write($data);
	}

	public function stream_close(): void
	{
		$this->handler->close();
	}

	public function stream_eof(): bool
	{
		return $this->handler->eof();
	}

	public function stream_flush(): bool
	{
		$this->handler->flush();

		return true;
	}

	public function stream_seek(int $offset, int $whence = SEEK_SET): bool
	{
		return $this->handler->seek($offset, $whence) >= 0;
	}

	public function stream_tell(): int
	{
		return $this->handler->tell();
	}

	/** @return array<string, mixed>|false */
	public function stream_stat(): array|false
	{
		return [];
	}

	/** Опции схемы raidkonunified из stream context (см. createResource() в C). */
	private function contextOptions(): array
	{
		return \stream_context_get_options($this->context)['raidkonunified'];
	}
}
