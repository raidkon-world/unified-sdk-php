<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exec\Execute;
use raidkon\unified\exec\ExecuteMode;
use raidkon\unified\exec\Option;
use raidkon\unified\polyfill\exec\Native;

use function raidkon\unified\polyfill\stream\toResource as streamToResource;

function exec(mixed $command, mixed &$output = null, mixed &$result_code = null): string|false
{
	$spec = commandArg($command);
	if ($spec === null) {
		return false;
	}

	$response = Execute::run(
		$spec,
		new Option(
			mode: ExecuteMode::Shell,
			captureStdout: true,
			captureStderr: false,
		),
	);

	$stdoutLines = \explode("\n", $response->getStdout());
	$output = $stdoutLines;
	$result_code = $response->getExitCode();

	if ($response->getStdout() === '') {
		return $response->getExitCode() === 0 ? '' : false;
	}

	return $stdoutLines[\array_key_last($stdoutLines)];
}

function system(mixed $command, mixed &$result_code = null): string|false
{
	$spec = commandArg($command);
	if ($spec === null) {
		return false;
	}

	$response = Execute::run(
		$spec,
		new Option(
			mode: ExecuteMode::Shell,
			stdoutPrint: true,
			captureStdout: true,
		),
	);

	$result_code = $response->getExitCode();

	if ($response->getStdout() === '') {
		return $response->getExitCode() === 0 ? '' : false;
	}

	$stdoutLines = \explode("\n", $response->getStdout());

	return $stdoutLines[\array_key_last($stdoutLines)];
}

function shell_exec(mixed $command): string|false|null
{
	$spec = commandArg($command);
	if ($spec === null) {
		return null;
	}

	$response = Execute::run(
		$spec,
		new Option(
			mode: ExecuteMode::Shell,
			captureStdout: true,
		),
	);

	return $response->getStdout() !== '' ? $response->getStdout() : null;
}

function passthru(mixed $command, mixed &$result_code = null): false|null
{
	$spec = commandArg($command);
	if ($spec === null) {
		return false;
	}

	$response = Execute::run(
		$spec,
		new Option(
			mode: ExecuteMode::Shell,
			stdoutPrint: true,
			captureStdout: false,
		),
	);

	$result_code = $response->getExitCode();

	return null;
}

function proc_open(
	mixed $command,
	mixed $descriptorSpec,
	mixed &$pipes,
	mixed $cwd = null,
	mixed $env = null,
	mixed $options = null,
): mixed {
	if ($command === null || !\is_array($descriptorSpec)) {
		return false;
	}

	if (!descriptorSpecIsPipeOnly($descriptorSpec)) {
		return proc_open_native($command, $descriptorSpec, $pipes, $cwd, $env, $options);
	}

	$spec = parseProcOpenCommand($command);
	if ($spec === null) {
		return false;
	}

	$response = Execute::run(
		$spec,
		optionFromDescriptorSpec($command, $descriptorSpec, $cwd, $env),
	);

	$process = $response->getProcess();

	if ($process === null || !$response->hasProcessControl()) {
		return false;
	}

	$pipes = procPipesFromProcess($process);

	return toResource($process);
}

function popen(mixed $command, mixed $mode): mixed
{
	$spec = commandArg($command);
	if ($spec === null || !\is_string($mode)) {
		return false;
	}

	$response = Execute::run(
		$spec,
		new Option(
			mode: ExecuteMode::Shell,
			controlExecute: true,
			stdinPipe: $mode === 'w',
			captureStdout: $mode === 'r',
			captureStderr: false,
			wait: false,
		),
	);

	if (!$response->hasProcessControl() || $response->getProcess() === null) {
		return false;
	}

	$process = $response->getProcess();
	$stream = $process->getPipes()?->getPrimaryStream();
	$resource = $stream !== null ? streamToResource($stream) : null;
	if ($resource === null || !\is_resource($resource)) {
		return false;
	}

	PopenRegistry::register($resource, $process);

	return $resource;
}

function pclose(mixed $handle): int
{
	if (!\is_resource($handle)) {
		return -1;
	}

	if (PopenRegistry::has($handle)) {
		return PopenRegistry::close($handle);
	}

	return (int) Native::call('pclose', [$handle]);
}

function proc_close(mixed $process): int
{
	$unified = resolveUnifiedProcess($process);
	if ($unified !== null) {
		$pipeStreams = \array_values($unified->getPipes()?->toExportProcArray() ?? []);
		$exitCode = $unified->close();
		if (\is_resource($process) && isProcessResource($process)) {
			markProcessResourceClosed($process);
			destroyProcessResource($process);
			if (!$unified->shouldReleaseHandlerWhenResourceDestroyed()) {
				ProcPipeOrphanRegistry::retain($unified, $pipeStreams);
			}
		}

		return $exitCode;
	}

	return (int) Native::call('proc_close', [$process]);
}

function proc_get_status(mixed $process): array
{
	$unified = resolveUnifiedProcess($process);
	if ($unified !== null) {
		return $unified->getStatus()->toProcArray();
	}

	$result = Native::call('proc_get_status', [$process]);

	return \is_array($result) ? $result : [];
}

function proc_terminate(mixed $process, mixed $signal = 15): bool
{
	$unified = resolveUnifiedProcess($process);
	if ($unified === null) {
		return (bool) Native::call('proc_terminate', [$process, $signal]);
	}

	$sig = isset($signal) && \is_int($signal) ? $signal : 15;

	return $unified->kill($sig);
}

function proc_nice(mixed $priority): bool
{
	if (!\is_int($priority)) {
		return false;
	}

	return Execute::setHostPriority(fromIncrement($priority));
}

function escapeshellarg(mixed $arg): string
{
	return (string) Native::call('escapeshellarg', [$arg]);
}

function escapeshellcmd(mixed $command): string
{
	return (string) Native::call('escapeshellcmd', [$command]);
}
