<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class Wire
{
	public static function u8(string $bytes, int $offset): int
	{
		return \ord($bytes[$offset]);
	}

	public static function u16le(string $bytes, int $offset): int
	{
		if ($offset < 0 || $offset + 2 > \strlen($bytes)) {
			return 0;
		}

		$parts = \unpack('v', $bytes, $offset);

		return $parts === false ? 0 : $parts[1];
	}

	public static function u32le(string $bytes, int $offset): int
	{
		if ($offset < 0 || $offset + 4 > \strlen($bytes)) {
			return 0;
		}

		$parts = \unpack('V', $bytes, $offset);

		return $parts === false ? 0 : $parts[1];
	}

	public static function u64le(string $bytes, int $offset): int
	{
		if ($offset < 0 || $offset + 8 > \strlen($bytes)) {
			return 0;
		}

		$parts = \unpack('V2', \substr($bytes, $offset, 8));
		if ($parts === false) {
			return 0;
		}

		return ($parts[2] << 32) | $parts[1];
	}

	public static function packU8(int $value): string
	{
		return \chr($value & 0xFF);
	}

	public static function packU16le(int $value): string
	{
		return \pack('v', $value);
	}

	public static function packU32le(int $value): string
	{
		return \pack('V', $value);
	}

	public static function packU64le(int $value): string
	{
		return \pack('P', $value);
	}

	public static function packU(int $bits, int $value): string
	{
		$bytes = (int) \ceil($bits / 8);
		$packed = '';
		for ($i = 0; $i < $bytes; $i++) {
			$packed .= \chr(($value >> (8 * $i)) & 0xFF);
		}

		return $packed;
	}

	public static function uLe(string $bytes, int $offset, int $bits): int
	{
		$bytesCount = (int) \ceil($bits / 8);
		$value = 0;
		for ($i = 0; $i < $bytesCount; $i++) {
			$value |= \ord($bytes[$offset + $i]) << (8 * $i);
		}

		return $value;
	}
}
