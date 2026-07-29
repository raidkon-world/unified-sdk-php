<?php
declare(strict_types=1);

namespace raidkon\unified\exceptions {

/**
 * Правила подавления исключений.
 * При mute: unified FS возвращает null вместо throw (не false, в отличие от PHP).
 */
	final class Rule
	{
		public const FS = 'fs';
		public const EXEC = 'exec';

	/** @var array<string, true> */
	private static array $muted = [];

	public static function mute(string $rule): void
	{
		self::$muted[$rule] = true;
	}

	public static function unmute(string $rule): void
	{
		unset(self::$muted[$rule]);
	}

	public static function isMuted(string $rule): bool
	{
		return isset(self::$muted[$rule]);
	}

	/**
	 * @template T
	 * @param \Closure(): T $callback
	 * @return T
	 */
	public static function muted(\Closure $callback, string $rule = self::FS): mixed
	{
		self::mute($rule);
		try {
			return $callback();
		} finally {
			self::unmute($rule);
		}
	}
}

}
