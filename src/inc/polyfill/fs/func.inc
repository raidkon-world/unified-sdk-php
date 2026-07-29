<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\StatInfo;
use raidkon\unified\fs\interfaces\StatInfoInterface;

/** @return array<string, int> */
function statInfoToArray(StatInfoInterface $stat): array
{
	return [
		'dev' => $stat->getDev(),
		'ino' => $stat->getIno(),
		'mode' => $stat->getMode(),
		'nlink' => $stat->getNlink(),
		'uid' => $stat->getUid(),
		'gid' => $stat->getGid(),
		'rdev' => $stat->getRdev(),
		'size' => $stat->getSize(),
		'atime' => $stat->getAtime(),
		'mtime' => $stat->getMtime(),
		'ctime' => $stat->getCtime(),
		'blksize' => $stat->getBlksize(),
		'blocks' => $stat->getBlocks(),
	];
}

/** @param array<int|string, int> $stat */
function statInfoFromArray(array $stat): StatInfo
{
	return new StatInfo(
		(int) ($stat['dev'] ?? $stat[0] ?? 0),
		(int) ($stat['ino'] ?? $stat[1] ?? 0),
		(int) ($stat['mode'] ?? $stat[2] ?? 0),
		(int) ($stat['nlink'] ?? $stat[3] ?? 0),
		(int) ($stat['uid'] ?? $stat[4] ?? 0),
		(int) ($stat['gid'] ?? $stat[5] ?? 0),
		(int) ($stat['rdev'] ?? $stat[6] ?? 0),
		(int) ($stat['size'] ?? $stat[7] ?? 0),
		(int) ($stat['atime'] ?? $stat[8] ?? 0),
		(int) ($stat['mtime'] ?? $stat[9] ?? 0),
		(int) ($stat['ctime'] ?? $stat[10] ?? 0),
		(int) ($stat['blksize'] ?? $stat[11] ?? 0),
		(int) ($stat['blocks'] ?? $stat[12] ?? 0),
	);
}

function glob(string $pattern, int $flags = 0): array|false
{
	return InvokeMeta::forward('glob', [$pattern, $flags]);
}

function realpath(string $path): string|false
{
	return InvokeMeta::forward('realpath', [$path]);
}

function chdir(string $directory): bool
{
	return InvokeMeta::forward('chdir', [$directory]);
}

function getcwd(): string|false
{
	return InvokeMeta::forward('getcwd', []);
}

function scandir(string $directory, int $sorting_order = 0, $context = null): array|false
{
	return InvokeMeta::forward('scandir', [$directory, $sorting_order, $context]);
}

function is_file(string $filename): bool
{
	return InvokeMeta::forward('is_file', [$filename], true);
}

function is_dir(string $filename): bool
{
	return InvokeMeta::forward('is_dir', [$filename], true);
}

function file_exists(string $filename): bool
{
	return InvokeMeta::forward('file_exists', [$filename], true);
}

function pathinfo(string $path, int $flags = 15): array|string
{
	return InvokeMeta::forward('pathinfo', [$path, $flags]);
}

function file_get_contents(string $filename, bool $use_include_path = false, $context = null, int $offset = 0, ?int $length = null): string|false
{
	return InvokeMeta::forward('file_get_contents', [$filename, $use_include_path, $context, $offset, $length]);
}

function file(string $filename, int $flags = 0, $context = null): array|false
{
	return InvokeMeta::forward('file', [$filename, $flags, $context]);
}

function readfile(string $filename, bool $use_include_path = false, $context = null): int|false
{
	return InvokeMeta::forward('readfile', [$filename, $use_include_path, $context]);
}

function highlight_file(string $filename, bool $return = false): string|bool
{
	return InvokeMeta::forward('highlight_file', [$filename, $return]);
}

function show_source(string $filename, bool $return = false): string|bool
{
	return InvokeMeta::forward('show_source', [$filename, $return]);
}

function fopen(string $filename, string $mode, bool $use_include_path = false, $context = null): mixed
{
	return InvokeMeta::forward('fopen', [$filename, $mode, $use_include_path, $context]);
}

function stat(string $filename): array|false
{
	return InvokeMeta::forward('stat', [$filename]);
}

function lstat(string $filename): array|false
{
	return InvokeMeta::forward('lstat', [$filename]);
}

function filesize(string $filename): int|false
{
	return InvokeMeta::forward('filesize', [$filename]);
}

function filetype(string $filename): string|false
{
	return InvokeMeta::forward('filetype', [$filename]);
}

function filemtime(string $filename): int|false
{
	return InvokeMeta::forward('filemtime', [$filename], true);
}

function fileatime(string $filename): int|false
{
	return InvokeMeta::forward('fileatime', [$filename]);
}

function filectime(string $filename): int|false
{
	return InvokeMeta::forward('filectime', [$filename]);
}

function fileperms(string $filename): int|false
{
	return InvokeMeta::forward('fileperms', [$filename]);
}

function fileowner(string $filename): int|false
{
	return InvokeMeta::forward('fileowner', [$filename]);
}

function filegroup(string $filename): int|false
{
	return InvokeMeta::forward('filegroup', [$filename]);
}

function fileinode(string $filename): int|false
{
	return InvokeMeta::forward('fileinode', [$filename]);
}

function is_link(string $filename): bool
{
	return InvokeMeta::forward('is_link', [$filename]);
}

function readlink(string $path): string|false
{
	return InvokeMeta::forward('readlink', [$path]);
}

function linkinfo(string $path): int|false
{
	return InvokeMeta::forward('linkinfo', [$path]);
}

function is_readable(string $filename): bool
{
	return InvokeMeta::forward('is_readable', [$filename]);
}

function is_writable(string $filename): bool
{
	return InvokeMeta::forward('is_writable', [$filename]);
}

function is_executable(string $filename): bool
{
	return InvokeMeta::forward('is_executable', [$filename]);
}

function disk_free_space(string $directory): float|false
{
	return InvokeMeta::forward('disk_free_space', [$directory]);
}

function diskfreespace(string $directory): float|false
{
	return InvokeMeta::forward('diskfreespace', [$directory]);
}

function disk_total_space(string $directory): float|false
{
	return InvokeMeta::forward('disk_total_space', [$directory]);
}

function dir(string $directory, $context = null): \Directory|false
{
	return InvokeMeta::forward('dir', [$directory, $context]);
}

function opendir(string $directory, $context = null): mixed
{
	return InvokeMeta::forward('opendir', [$directory, $context]);
}

function readdir($dir_handle = null): string|false
{
	return InvokeMeta::forward('readdir', [$dir_handle]);
}

function closedir($dir_handle = null): void
{
	InvokeMeta::forward('closedir', [$dir_handle]);
}

function rewinddir($dir_handle = null): void
{
	InvokeMeta::forward('rewinddir', [$dir_handle]);
}

function mime_content_type($filename): string|false
{
	return InvokeMeta::forward('mime_content_type', [$filename]);
}

function file_put_contents(string $filename, mixed $data, int $flags = 0, $context = null): int|false
{
	return InvokeMeta::forward('file_put_contents', [$filename, $data, $flags, $context]);
}

function chroot(string $directory): bool
{
	return InvokeMeta::forward('chroot', [$directory]);
}

function mkdir(string $directory, int $permissions = 511, bool $recursive = false, $context = null): bool
{
	return InvokeMeta::forward('mkdir', [$directory, $permissions, $recursive, $context]);
}

function rmdir(string $directory, $context = null): bool
{
	return InvokeMeta::forward('rmdir', [$directory, $context]);
}

function unlink(string $filename, $context = null): bool
{
	return InvokeMeta::forward('unlink', [$filename, $context]);
}

function rename(string $from, string $to, $context = null): bool
{
	return InvokeMeta::forward('rename', [$from, $to, $context]);
}

function copy(string $from, string $to, $context = null): bool
{
	return InvokeMeta::forward('copy', [$from, $to, $context]);
}

function link(string $target, string $link): bool
{
	return InvokeMeta::forward('link', [$target, $link]);
}

function symlink(string $target, string $link): bool
{
	return InvokeMeta::forward('symlink', [$target, $link]);
}

function touch(string $filename, ?int $mtime = null, ?int $atime = null): bool
{
	return InvokeMeta::forward('touch', [$filename, $mtime, $atime]);
}

function chmod(string $filename, int $permissions): bool
{
	return InvokeMeta::forward('chmod', [$filename, $permissions]);
}

function chown(string $filename, string|int $user): bool
{
	return InvokeMeta::forward('chown', [$filename, $user]);
}

function chgrp(string $filename, string|int $group): bool
{
	return InvokeMeta::forward('chgrp', [$filename, $group]);
}

function tempnam(string $directory, string $prefix): string|false
{
	return InvokeMeta::forward('tempnam', [$directory, $prefix]);
}
