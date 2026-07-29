<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exec\ExecuteMode;
use raidkon\unified\exec\ExecuteSpec;
use raidkon\unified\exec\ExecuteSpecCompiler;
use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\exec\Option;
use raidkon\unified\exec\SchedulerPriority;
use raidkon\unified\polyfill\exec\Native;

function commandArg(mixed $command): ?ExecuteSpec
 {}

function parseProcOpenCommand(mixed $command): ?ExecuteSpec
 {}

/** @param array<int, array<int, mixed>> $descriptorSpec */
function descriptorSpecIsPipeOnly(array $descriptorSpec): bool
 {}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorNeedsStdin(array $descriptorSpec): bool
 {}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorCapturesStdout(array $descriptorSpec): bool
 {}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorCapturesStderr(array $descriptorSpec): bool
 {}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorRedirectsStderrToStdout(array $descriptorSpec): bool
 {}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function optionFromDescriptorSpec(
	mixed $command,
	array $descriptorSpec,
	mixed $cwd = null,
	mixed $env = null,
): Option  {}

function resolveUnifiedProcess(mixed $handle): ?ExecuteProcessInterface
 {}

function proc_open_native(
	mixed $command,
	mixed $descriptorSpec,
	mixed &$pipes,
	mixed $cwd = null,
	mixed $env = null,
	mixed $options = null,
): mixed  {}

/** proc_nice(int $increment) → {@see SchedulerPriority}. */
function fromIncrement(int $increment): SchedulerPriority
 {}
