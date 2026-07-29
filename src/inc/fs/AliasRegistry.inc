<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\AliasRegistryInterface;

/**
 * C-backed alias registry (mount ↔ handler path).
 */
final class AliasRegistry implements AliasRegistryInterface
{
	/**
	 * Регистрирует mount → handler roots для resolve (handler URI → mount-path).
	 *
	 * Пример:
	 * ```php
	 * AliasRegistry::register('/app1', ['composite://workspace1', 'cm://workspace1']);
	 * AliasRegistry::register('/app2', ['composite://workspace2', 'cm://workspace2']);
	 * Path::absolute('composite://workspace1'); // /app1
	 * Path::absolute('composite://workspace2'); // /app2
	 *
	 * AliasRegistry::register('/app1', 'vfs://overlay', replace: false);
	 * ```
	 *
	 * @param string|list<string> $dest
	 */
	public static function register(
		string $mount,
		string|array $dest,
		bool $replace = true,
		?string $default = null,
	): void
	{
		\raidkon\unified\fs\handler\alias\register($mount, $dest, $replace, $default);
	}

	/**
	 * Снимает mount и все привязанные к нему stream roots.
	 *
	 * Как работает: удаляет запись из C-реестра по точному mount-префиксу.
	 *
	 * Пример:
	 * ```php
	 * AliasRegistry::unregister('/app');
	 * ```
	 */
	public static function unregister(string $mount): void
	{
		\raidkon\unified\fs\handler\alias\unregister($mount);
	}

	/**
	 * Полностью очищает реестр alias.
	 *
	 * Как работает: сбрасывает все mount ↔ stream соответствия (обычно между тестами или при shutdown).
	 *
	 * Пример:
	 * ```php
	 * AliasRegistry::clear();
	 * ```
	 */
	public static function clear(): void
	{
		\raidkon\unified\fs\handler\alias\clear();
	}

	/**
	 * Проверяет, зарегистрирован ли mount.
	 *
	 * Как работает: точное сравнение нормализованного mount-префикса с записями реестра.
	 *
	 * Пример:
	 * ```php
	 * AliasRegistry::has('/app'); // true после register('/app', ...)
	 * ```
	 */
	public static function has(string $mount): bool
	{
		return \raidkon\unified\fs\handler\alias\has($mount);
	}

	/**
	 * Возвращает список всех зарегистрированных mount-префиксов.
	 *
	 * Как работает: обход C-реестра; порядок соответствует внутренней сортировке (longest prefix first).
	 *
	 * @return list<string>
	 *
	 * Пример:
	 * ```php
	 * AliasRegistry::list(); // ['/app', '/vendor']
	 * ```
	 */
	public static function list(): array
	{
		/** @var list<string> */
		return \raidkon\unified\fs\handler\alias\list();
	}

	/**
	 * Преобразует handler-path в mount-path.
	 *
	 * @example AliasRegistry::resolve('composite://ws/src/Foo.php') // → '/app/src/Foo.php'
	 */
	public static function resolve(string $path): string
	{
		return \raidkon\unified\fs\handler\alias\resolve($path);
	}

	/**
	 * Нормализует пути в результатах FS-функций для отдачи наружу (resolve alias).
	 *
	 * @param mixed $value
	 */
	public static function exportPath(mixed $value): mixed
	{
		return \raidkon\unified\fs\handler\alias\present($value);
	}
}
