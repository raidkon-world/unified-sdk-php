<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream\enums;


if (\enum_exists(__NAMESPACE__ . '\\StreamType', false)) {
	return;
}
/**
 * {@see stream_get_meta_data()} {@code stream_type} — все известные значения PHP + custom ops.
 */
enum StreamType: string
{
	case Stdio = 'STDIO';
	case Process = 'process';
	case TcpSocket = 'tcp_socket';
	case UdpSocket = 'udp_socket';
	case TcpSocketSsl = 'tcp_socket/ssl';
	case Memory = 'memory';
	case Temp = 'temp';
	case Directory = 'directory';
	case Input = 'input';
	case Output = 'output';
	case RaidkonUnified = 'raidkon unified';

	/** Строка для {@see stream_get_meta_data()} {@code stream_type}. */
	public function toMetaString(): string
	{
		return $this->value;
	}

	public static function fromMetaString(string $streamType): ?self
	{
		return self::tryFrom($streamType);
	}

	/** IO-потоки (byte stream: fread/fwrite). */
	public function isIo(): bool
	{
		return match ($this) {
			self::Stdio,
			self::Process,
			self::Memory,
			self::Temp,
			self::Input,
			self::Output,
			self::RaidkonUnified,
			self::TcpSocket,
			self::UdpSocket,
			self::TcpSocketSsl => true,
			self::Directory => false,
		};
	}

	/** Сетевой поток (TCP/UDP/TLS). */
	public function isSocket(): bool
	{
		return match ($this) {
			self::TcpSocket, self::UdpSocket, self::TcpSocketSsl => true,
			default => false,
		};
	}

	/** Каталог ({@see readdir()} / {@see rewinddir()}). */
	public function isDirectory(): bool
	{
		return $this === self::Directory;
	}

	/** Соответствует {@see DirectoryStreamInterface}. */
	public function matchesDirectoryStreamInterface(): bool
	{
		return $this->isDirectory();
	}

	/** Соответствует {@see SocketStreamInterface}. */
	public function matchesSocketStreamInterface(): bool
	{
		return $this->isSocket();
	}

	/** Соответствует {@see StreamInterface} (не socket). */
	public function matchesIoStreamInterface(): bool
	{
		return $this->isIo() && !$this->isSocket();
	}
}
