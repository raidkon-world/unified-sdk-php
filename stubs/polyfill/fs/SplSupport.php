<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\fs\AliasRegistry;
use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\Path;

function spl_absolute_path(string $path): string
 {}

function spl_path(string $path): string
 {}

function spl_path_info(string $path): EntityInfoInterface
 {}

function spl_path_type_string(?PathType $type): string|false
 {}

/** @return list<string> */
function spl_dir_entries(string $path): array
 {}

function spl_fnmatch_path(string $pattern, string $filename): string
 {}
