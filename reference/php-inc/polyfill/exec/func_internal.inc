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
{
	if (!\is_string($command) || $command === '') {
		return null;
	}

	return ExecuteSpecCompiler::fromString($command);
}

function parseProcOpenCommand(mixed $command): ?ExecuteSpec
{
	if ($command === null) {
		return null;
	}

	try {
		return \is_array($command)
			? ExecuteSpecCompiler::fromArgv($command)
			: ExecuteSpecCompiler::fromString((string) $command);
	} catch (\Throwable) {
		return null;
	}
}

/** @param array<int, array<int, mixed>> $descriptorSpec */
function descriptorSpecIsPipeOnly(array $descriptorSpec): bool
{
	if ($descriptorSpec === []) {
		return false;
	}

	foreach ($descriptorSpec as $spec) {
		if (!\is_array($spec) || ($spec[0] ?? null) !== 'pipe') {
			return false;
		}
	}

	return true;
}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorNeedsStdin(array $descriptorSpec): bool
{
	return isset($descriptorSpec[0]);
}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorCapturesStdout(array $descriptorSpec): bool
{
	return isset($descriptorSpec[1]);
}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorCapturesStderr(array $descriptorSpec): bool
{
	if (!isset($descriptorSpec[2])) {
		return false;
	}

	return !descriptorRedirectsStderrToStdout($descriptorSpec);
}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function descriptorRedirectsStderrToStdout(array $descriptorSpec): bool
{
	if (!isset($descriptorSpec[2]) || !\is_array($descriptorSpec[2])) {
		return false;
	}

	return ($descriptorSpec[2][0] ?? null) === 'redirect'
		&& ($descriptorSpec[2][1] ?? null) === 1;
}

/** @param array<int, array<string, mixed>> $descriptorSpec */
function optionFromDescriptorSpec(
	mixed $command,
	array $descriptorSpec,
	mixed $cwd = null,
	mixed $env = null,
): Option {
	return new Option(
		mode: \is_array($command) ? ExecuteMode::Direct : ExecuteMode::Shell,
		controlExecute: true,
		wait: false,
		stdinPipe: descriptorNeedsStdin($descriptorSpec),
		captureStdout: descriptorCapturesStdout($descriptorSpec),
		captureStderr: descriptorCapturesStderr($descriptorSpec),
		mergeStderrToStdout: descriptorRedirectsStderrToStdout($descriptorSpec),
		cwd: \is_string($cwd) && $cwd !== '' ? $cwd : null,
		env: \is_array($env) ? $env : null,
	);
}

function isProcessHandle(mixed $handle): bool
{
	if (\is_resource($handle)) {
		return true;
	}

	return \is_object($handle) && isProcessResource($handle);
}

function resolveUnifiedProcess(mixed $handle): ?ExecuteProcessInterface
{
	if (!isProcessHandle($handle)) {
		return null;
	}

	$process = processFromResource($handle);

	return $process instanceof ExecuteProcessInterface ? $process : null;
}

function proc_open_native(
	mixed $command,
	mixed $descriptorSpec,
	mixed &$pipes,
	mixed $cwd = null,
	mixed $env = null,
	mixed $options = null,
): mixed {
	$nativeArgs = [
		$command,
		$descriptorSpec,
		&$pipes,
		$cwd,
		$env,
		$options ?? [],
	];
	$process = Native::call('proc_open', $nativeArgs);
	if (!\is_resource($process) && !(\is_object($process) && $process instanceof \Resource)) {
		return false;
	}

	return $process;
}

/** proc_nice(int $increment) → {@see SchedulerPriority}. */
function fromIncrement(int $increment): SchedulerPriority
{
	if ($increment === 0) {
		return SchedulerPriority::Normal;
	}

	return match (true) {
		$increment <= -5 => SchedulerPriority::Highest,
		$increment < 0 => SchedulerPriority::High,
		$increment <= 3 => SchedulerPriority::Low,
		default => SchedulerPriority::Lowest,
	};
}
