<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\stream;


if (\function_exists(__NAMESPACE__ . '\\stream_select')) {
	return;
}

require_once __DIR__ . '/func_internal.inc';
/**
 * {@see stream_select()} с повтором при EINTR (embed / Go host сигналы).
 *
 * @param array<int, resource>|null $read
 * @param array<int, resource>|null $write
 * @param array<int, resource>|null $except
 */
function stream_select(
	?array &$read,
	?array &$write,
	?array &$except,
	?int $seconds,
	?int $microseconds = 0,
): int|false {
	$deadline = null;
	$sec = $seconds;
	$usec = $microseconds;
	if (($sec ?? 0) !== 0 || ($usec ?? 0) !== 0) {
		$deadline = \microtime(true) + ($sec ?? 0) + ($usec ?? 0) / 1_000_000;
	}

	for (;;) {
		if ($deadline !== null) {
			$remaining = $deadline - \microtime(true);
			if ($remaining <= 0) {
				$read = [];
				$write = [];
				$except = [];
				return 0;
			}
			$sec = (int) \floor($remaining);
			$usec = (int) \round(($remaining - $sec) * 1_000_000);
			if ($usec >= 1_000_000) {
				$sec++;
				$usec -= 1_000_000;
			}
		}

		$r = $read;
		$w = $write;
		$e = $except;
		if (!hasWatchStreams($r, $w, $e) && hasWatchStreams($read, $write, $except)) {
			if ($deadline !== null && \microtime(true) >= $deadline) {
				$read = [];
				$write = [];
				$except = [];
				return 0;
			}

			\usleep(1000);
			continue;
		}
		$errBefore = \error_get_last();
		$nativeArgs = [&$r, &$w, &$e, $sec, $usec];
		try {
			$n = @Native::call('stream_select', $nativeArgs);
		} catch (\ValueError $e) {
			if (!\str_contains($e->getMessage(), 'No stream arrays were passed')) {
				throw $e;
			}
			$n = false;
		}
		$errAfter = \error_get_last();

		if ($n !== false) {
			$read = $r;
			$write = $w;
			$except = $e;

			return (int) $n;
		}

		if (isSelectInterrupted($errBefore, $errAfter)) {
			continue;
		}

		// Custom error_handler may swallow EINTR warnings (ProcOpenStreamSelectTest).
		if (hasWatchStreams($read, $write, $except)
			&& streamSelectArraysUnchanged($read, $r)
			&& streamSelectArraysUnchanged($write, $w)
			&& streamSelectArraysUnchanged($except, $e)) {
			if ($deadline !== null && \microtime(true) >= $deadline) {
				$read = [];
				$write = [];
				$except = [];
				return 0;
			}

			\usleep(1000);
			continue;
		}

		return false;
	}
}
