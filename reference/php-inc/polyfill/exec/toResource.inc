<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exceptions\exec\Exception as ExecException;
use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\exec\interfaces\ExecuteResponseInterface;
use raidkon\unified\polyfill\exec\interfaces\NativeBackedProcInterface;
use function raidkon\unified\polyfill\exec\createResource;
use function raidkon\unified\polyfill\exec\isProcessResource;
use function raidkon\unified\polyfill\stream\toResource as streamToResource;

/**
 * Приводит process handler или unified process resource к {@see createResource()} / PHP resource.
 *
 * @param array<int, \resource>|null $pipes заполняется как {@code proc_open(..., &$pipes)}
 *
 * @return \resource|false
 */
function toResource(mixed $res, ?array &$pipes = null): mixed
{
	if (\is_resource($res) && isProcessResource($res)) {
		return $res;
	}

	if ($res instanceof NativeBackedProcInterface) {
		return $res->getNativeResource();
	}

	if ($res instanceof ExecuteProcessInterface) {
		if ($pipes !== null) {
			$pipes = procPipesFromProcess($res);
		}

		return createResource($res);
	}

	if ($res instanceof ExecuteResponseInterface) {
		if (!$res->hasProcessControl() || $res->getProcess() === null) {
			if ($pipes !== null) {
				$pipes = [];
			}

			return false;
		}

		return toResource($res->getProcess(), $pipes);
	}

	throw new ExecException(
		'toResource(): expected unified process resource, ExecuteProcessInterface or ExecuteResponseInterface, '
		. \get_debug_type($res) . ' given',
	);
}

/**
 * Pipe array для {@see proc_open()} из управляемого процесса.
 *
 * @return array<int, \resource>
 */
function procPipesFromProcess(ExecuteProcessInterface $process): array
{
	$pipes = [];
	$processPipes = $process->getPipes();
	if ($processPipes === null) {
		return $pipes;
	}

	foreach ($processPipes->toExportProcArray() as $index => $stream) {
		if ($stream !== null) {
			$pipes[$index] = streamToResource($stream);
		}
	}

	return $pipes;
}
