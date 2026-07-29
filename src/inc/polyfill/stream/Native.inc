<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;

/** C-runtime bridge: вызов оригинальных PHP internal stream-функций без рекурсии через override. */
final class Native
{
	/** @param list<mixed> $args */
	public static function call(string $internal, array $args): mixed
	{
		if (\function_exists('raidkon_unified_stream_native')) {
			return \raidkon_unified_stream_native($internal, $args);
		}

		return self::phpFallback($internal, $args);
	}

	/** @param list<mixed> $args */
	private static function phpFallback(string $internal, array $args): mixed
	{
		$global = '\\' . \ltrim($internal, '\\');

		return (new \ReflectionFunction($global))->invokeArgs($args);
	}
}
