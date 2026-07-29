<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exec\Execute;
use raidkon\unified\exec\ExecuteMode;
use raidkon\unified\exec\Option;
use raidkon\unified\polyfill\exec\Native;

use function raidkon\unified\polyfill\stream\toResource as streamToResource;

function exec(mixed $command, mixed &$output = null, mixed &$result_code = null): string|false
 {}

function system(mixed $command, mixed &$result_code = null): string|false
 {}

function shell_exec(mixed $command): string|false|null
 {}

function passthru(mixed $command, mixed &$result_code = null): false|null
 {}

function proc_open(
	mixed $command,
	mixed $descriptorSpec,
	mixed &$pipes,
	mixed $cwd = null,
	mixed $env = null,
	mixed $options = null,
): mixed  {}

function popen(mixed $command, mixed $mode): mixed
 {}

function pclose(mixed $handle): int
 {}

function proc_close(mixed $process): int
 {}

function proc_get_status(mixed $process): array
 {}

function proc_terminate(mixed $process, mixed $signal = 15): bool
 {}

function proc_nice(mixed $priority): bool
 {}

function escapeshellarg(mixed $arg): string
 {}

function escapeshellcmd(mixed $command): string
 {}
