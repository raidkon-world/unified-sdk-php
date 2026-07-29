<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

use raidkon\unified\fs\Path;

final class InternalPath
{
	public static function norm(string $path): string
	{
		$path = \str_replace('\\', '/', $path);
		$path = \trim($path, '/');
		if ($path === '.' || $path === '') {
			return '';
		}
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

	public static function toInternal(string $mountPath, string $canonicalPath): ?string
	{
		$mount = \rtrim($mountPath, '/');
		if ($canonicalPath === $mount) {
			return '';
		}
		$prefix = $mount . '/';
		if (!\str_starts_with($canonicalPath, $prefix)) {
			return null;
		}

		return self::norm(\substr($canonicalPath, \strlen($prefix)));
	}

	public static function fromInternal(string $mountPath, string $internal): string
	{
		$mount = \rtrim($mountPath, '/');
		if ($internal === '') {
			return $mount;
		}

		return $mount . '/' . $internal;
	}

	public static function dirname(string $internal): string
	{
		if ($internal === '') {
			return '';
		}
		$pos = \strrpos($internal, '/');
		if ($pos === false) {
			return '';
		}

		return \substr($internal, 0, $pos);
	}

	public static function basename(string $internal): string
	{
		if ($internal === '') {
			return '';
		}
		$pos = \strrpos($internal, '/');

		return $pos === false ? $internal : \substr($internal, $pos + 1);
	}

	public static function join(string $parent, string $name): string
	{
		return $parent === '' ? $name : $parent . '/' . $name;
	}

	public static function depth(string $internal): int
	{
		if ($internal === '') {
			return 0;
		}

		return \substr_count($internal, '/') + 1;
	}

	public static function segments(string $internal): array
	{
		if ($internal === '') {
			return [];
		}

		return \explode('/', $internal);
	}

	public static function fromPath(string $mountPath, string $path): ?string
	{
		if (!Path::of($path)->getInfo()->isAbsolute()) {
			return null;
		}

		return self::toInternal($mountPath, Path::absolute($path));
	}
}
