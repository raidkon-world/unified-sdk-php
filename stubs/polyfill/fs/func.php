<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\StatInfo;
use raidkon\unified\fs\interfaces\StatInfoInterface;

/** @return array<string, int> */
function statInfoToArray(StatInfoInterface $stat): array
 {}

/** @param array<int|string, int> $stat */
function statInfoFromArray(array $stat): StatInfo
 {}

function glob(string $pattern, int $flags = 0): array|false
 {}

function realpath(string $path): string|false
 {}

function chdir(string $directory): bool
 {}

function getcwd(): string|false
 {}

function scandir(string $directory, int $sorting_order = 0, $context = null): array|false
 {}

function is_file(string $filename): bool
 {}

function is_dir(string $filename): bool
 {}

function file_exists(string $filename): bool
 {}

function pathinfo(string $path, int $flags = 15): array|string
 {}

function file_get_contents(string $filename, bool $use_include_path = false, $context = null, int $offset = 0, ?int $length = null): string|false
 {}

function file(string $filename, int $flags = 0, $context = null): array|false
 {}

function readfile(string $filename, bool $use_include_path = false, $context = null): int|false
 {}

function highlight_file(string $filename, bool $return = false): string|bool
 {}

function show_source(string $filename, bool $return = false): string|bool
 {}

function fopen(string $filename, string $mode, bool $use_include_path = false, $context = null): mixed
 {}

function stat(string $filename): array|false
 {}

function lstat(string $filename): array|false
 {}

function filesize(string $filename): int|false
 {}

function filetype(string $filename): string|false
 {}

function filemtime(string $filename): int|false
 {}

function fileatime(string $filename): int|false
 {}

function filectime(string $filename): int|false
 {}

function fileperms(string $filename): int|false
 {}

function fileowner(string $filename): int|false
 {}

function filegroup(string $filename): int|false
 {}

function fileinode(string $filename): int|false
 {}

function is_link(string $filename): bool
 {}

function readlink(string $path): string|false
 {}

function linkinfo(string $path): int|false
 {}

function is_readable(string $filename): bool
 {}

function is_writable(string $filename): bool
 {}

function is_executable(string $filename): bool
 {}

function disk_free_space(string $directory): float|false
 {}

function diskfreespace(string $directory): float|false
 {}

function disk_total_space(string $directory): float|false
 {}

function dir(string $directory, $context = null): \Directory|false
 {}

function opendir(string $directory, $context = null): mixed
 {}

function readdir($dir_handle = null): string|false
 {}

function closedir($dir_handle = null): void
 {}

function rewinddir($dir_handle = null): void
 {}

function mime_content_type($filename): string|false
 {}

function file_put_contents(string $filename, mixed $data, int $flags = 0, $context = null): int|false
 {}

function chroot(string $directory): bool
 {}

function mkdir(string $directory, int $permissions = 511, bool $recursive = false, $context = null): bool
 {}

function rmdir(string $directory, $context = null): bool
 {}

function unlink(string $filename, $context = null): bool
 {}

function rename(string $from, string $to, $context = null): bool
 {}

function copy(string $from, string $to, $context = null): bool
 {}

function link(string $target, string $link): bool
 {}

function symlink(string $target, string $link): bool
 {}

function touch(string $filename, ?int $mtime = null, ?int $atime = null): bool
 {}

function chmod(string $filename, int $permissions): bool
 {}

function chown(string $filename, string|int $user): bool
 {}

function chgrp(string $filename, string|int $group): bool
 {}

function tempnam(string $directory, string $prefix): string|false
 {}
