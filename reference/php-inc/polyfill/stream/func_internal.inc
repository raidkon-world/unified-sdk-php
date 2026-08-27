<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\function_exists(__NAMESPACE__ . '\\isSelectInterrupted')) {
	return;
}
function isSelectInterrupted(?array $before, ?array $after): bool
{
	if ($after === $before || $after === null) {
		return false;
	}

	$msg = $after['message'] ?? '';

	return \str_contains($msg, 'Interrupted system call');
}

function hasWatchStreams(?array $read, ?array $write, ?array $except): bool
{
	return ($read !== null && $read !== [])
		|| ($write !== null && $write !== [])
		|| ($except !== null && $except !== []);
}

/** @param array<int, resource>|null $before */
/** @param array<int, resource>|null $after */
function streamSelectArraysUnchanged(?array $before, ?array $after): bool
{
	if ($before === null) {
		return $after === null;
	}

	if ($after === null) {
		return false;
	}

	return $before == $after;
}
