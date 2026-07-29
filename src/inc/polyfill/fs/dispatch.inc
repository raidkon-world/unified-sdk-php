<?php
declare(strict_types=1);

namespace {

/**
 * C hot path: raidkon_fs_invoke → invoke_start / invoke_merge.
 *
 * @param list<mixed> $args
 */
function raidkon_unified_fs_invoke_start(string $internal, array $args): mixed
{
	return \raidkon\unified\polyfill\fs\InvokeMeta::forward($internal, $args);
}

/**
 * @param list<mixed> $args
 */
function raidkon_unified_fs_invoke_merge(string $internal, array $args): mixed
{
	return \raidkon\unified\polyfill\fs\InvokeMeta::forward($internal, $args);
}

}
