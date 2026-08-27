<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\AliasRegistry;
use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\Path;

function spl_absolute_path(string $path): string
{
	return Path::absolute($path);
}

function spl_path(string $path): string
{
	return Path::absolute($path);
}

function spl_path_info(string $path): EntityInfoInterface
{
	return Path::of($path)->entity()->getInfo();
}

function spl_path_type_string(?PathType $type): string|false
{
	if ($type === null) {
		return false;
	}

	return match ($type) {
		PathType::File => 'file',
		PathType::Dir => 'dir',
		PathType::Link => 'link',
		PathType::Fifo => 'fifo',
		PathType::Char => 'char',
		PathType::Block => 'block',
		PathType::Socket => 'socket',
		default => 'unknown',
	};
}

/** @return list<string> */
function spl_dir_entries(string $path): array
{
	$tail = [];
	foreach (Path::of($path)->entities() as $entity) {
		$tail[] = $entity->basename();
	}
	\sort($tail, \SORT_STRING);

	return \array_merge(['.', '..'], $tail);
}

function spl_fnmatch_path(string $pattern, string $filename): string
{
	if (!\str_contains($pattern, '/') && !\str_contains($filename, '/')) {
		return AliasRegistry::resolve($filename);
	}

	return spl_path($filename);
}
