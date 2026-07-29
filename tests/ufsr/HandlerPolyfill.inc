<?php
declare(strict_types=1);

namespace raidkon\unified\fs\handler\path;

function normalize(string $path): string
{
	if ($path === '') {
		return '';
	}
	if (\preg_match('#^([a-zA-Z][a-zA-Z0-9+.-]*://)(.*)$#', $path, $m) === 1) {
		return $m[1] . collapse_path($m[2]);
	}
	if (!\str_starts_with($path, '/')) {
		return collapse_path($path);
	}

	return '/' . collapse_path(\ltrim($path, '/'));
}

function collapse_path(string $path): string
{
	$path = \str_replace('\\', '/', $path);
	$segments = [];
	foreach (\explode('/', $path) as $segment) {
		if ($segment === '' || $segment === '.') {
			continue;
		}
		if ($segment === '..') {
			\array_pop($segments);
			continue;
		}
		$segments[] = $segment;
	}

	return \implode('/', $segments);
}

function absolute(string $path): string
{
	if ($path === '') {
		return '';
	}
	if (\preg_match('#^[a-zA-Z][a-zA-Z0-9+.-]*://#', $path) === 1 || \str_starts_with($path, '/')) {
		return normalize($path);
	}
	$cwd = \getcwd();
	$base = \is_string($cwd) && $cwd !== '' ? \rtrim($cwd, '/') : '';

	return normalize(($base !== '' ? $base : '') . '/' . \ltrim($path, '/'));
}

namespace raidkon\unified\fs\handler\alias;

/** @var array<string, array{streams: list<string>, default: string}> */
$GLOBALS['__ufsr_test_alias_registry'] = [];

function register(
	string $mount,
	string|array $dest,
	bool $replace = true,
	?string $default = null,
): void {
	$mount = \raidkon\unified\fs\handler\path\normalize($mount);
	$streams = \is_array($dest) ? \array_values($dest) : [$dest];
	$defaultStream = $default ?? $streams[0];
	$existing = $GLOBALS['__ufsr_test_alias_registry'][$mount] ?? null;
	if ($existing !== null && !$replace) {
		$streams = \array_values(\array_unique([...$existing['streams'], ...$streams]));
		$defaultStream = $existing['default'];
	}
	$GLOBALS['__ufsr_test_alias_registry'][$mount] = [
		'streams' => $streams,
		'default' => $defaultStream,
	];
}

function unregister(string $mount): void
{
	unset($GLOBALS['__ufsr_test_alias_registry'][\raidkon\unified\fs\handler\path\normalize($mount)]);
}

function clear(): void
{
	$GLOBALS['__ufsr_test_alias_registry'] = [];
}

function has(string $mount): bool
{
	return isset($GLOBALS['__ufsr_test_alias_registry'][\raidkon\unified\fs\handler\path\normalize($mount)]);
}

/** @return list<string> */
function list_mounts(): array
{
	$mounts = \array_keys($GLOBALS['__ufsr_test_alias_registry']);
	\usort($mounts, static fn (string $a, string $b): int => \strlen($b) <=> \strlen($a));

	return $mounts;
}

/** @return list<string>|null */
function get(string $mount): ?array
{
	$mount = \raidkon\unified\fs\handler\path\normalize($mount);
	$entry = $GLOBALS['__ufsr_test_alias_registry'][$mount] ?? null;

	return $entry === null ? null : $entry['streams'];
}

function resolve(string $stream): string
{
	$stream = \str_replace('\\', '/', $stream);
	foreach ($GLOBALS['__ufsr_test_alias_registry'] as $mount => $entry) {
		foreach ($entry['streams'] as $root) {
			$root = \rtrim($root, '/');
			if ($stream === $root || \str_starts_with($stream, $root . '/')) {
				$suffix = $stream === $root ? '' : \substr($stream, \strlen($root));

				return \raidkon\unified\fs\handler\path\normalize($mount . $suffix);
			}
		}
	}

	return \raidkon\unified\fs\handler\path\normalize($stream);
}

function present(mixed $value): mixed
{
	if (\is_string($value)) {
		return resolve($value);
	}
	if (\is_array($value)) {
		foreach ($value as $key => $item) {
			$value[$key] = present($item);
		}
	}

	return $value;
}

namespace raidkon\unified\fs\handler\registry;

use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\PathInterface;

/** @var array<string, FsInterface> */
$GLOBALS['__ufsr_test_fs_registry'] = [];

function register(string $pathPrefix, FsInterface $handler, int $priority = 0): void
{
	$GLOBALS['__ufsr_test_fs_registry'][\rtrim($pathPrefix, '/')] = $handler;
}

function unregister(FsInterface $handler): void
{
	foreach ($GLOBALS['__ufsr_test_fs_registry'] as $prefix => $registered) {
		if ($registered === $handler) {
			unset($GLOBALS['__ufsr_test_fs_registry'][$prefix]);
		}
	}
}

function unregisterByPrefix(string $pathPrefix): void
{
	unset($GLOBALS['__ufsr_test_fs_registry'][\rtrim($pathPrefix, '/')]);
}

function clear(): void
{
	$GLOBALS['__ufsr_test_fs_registry'] = [];
}

function has(string $pathPrefix): bool
{
	return isset($GLOBALS['__ufsr_test_fs_registry'][\rtrim($pathPrefix, '/')]);
}

/** @return list<string> */
function list_mounts(): array
{
	return \array_keys($GLOBALS['__ufsr_test_fs_registry']);
}

function get(string $pathPrefix): ?FsInterface
{
	$prefix = \rtrim($pathPrefix, '/');

	return $GLOBALS['__ufsr_test_fs_registry'][$prefix] ?? null;
}

function resolve(PathInterface $path): FsInterface
{
	$candidate = \raidkon\unified\fs\handler\path\normalize($path->getPath());
	$best = '';
	$handler = null;
	foreach ($GLOBALS['__ufsr_test_fs_registry'] as $prefix => $registered) {
		if ($candidate === $prefix || \str_starts_with($candidate, $prefix . '/')) {
			if (\strlen($prefix) >= \strlen($best)) {
				$best = $prefix;
				$handler = $registered;
			}
		}
	}
	if ($handler === null) {
		throw new \LogicException('no Fs handler for path: ' . $candidate);
	}

	return $handler;
}

function native(): FsInterface
{
	throw new \LogicException('native Fs is not available in UFSR test polyfill');
}
