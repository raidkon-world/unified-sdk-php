<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\exec;

use raidkon\unified\exec\ExecuteMode;
use raidkon\unified\exec\ExecuteSpec;
use raidkon\unified\polyfill\exec\Native;
use raidkon\unified\exec\Option;
use raidkon\unified\exec\ProcessFileDescriptor;
use raidkon\unified\exec\ProcessIoDescriptorInterface;
use raidkon\unified\exec\ProcessPipeDescriptor;
use raidkon\unified\exec\ProcessPipes;
use raidkon\unified\exec\ProcessRedirectDescriptor;
use raidkon\unified\exec\ProcessStatus;
use raidkon\unified\exec\interfaces\ExecuteProcessInterface;
use raidkon\unified\exec\interfaces\ProcessHandleInterface;
use raidkon\unified\exec\interfaces\ProcessPipesInterface;
use raidkon\unified\polyfill\exec\interfaces\NativeBackedProcInterface;
use raidkon\unified\polyfill\exec\interfaces\BaseProcessInterface;
use raidkon\unified\polyfill\stream\ResourceStream;
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Native proc_open path: {@see ExecuteProcessInterface} без virtual resource / polyfill exec override.
 */
final class NativeProxy implements ExecuteProcessInterface, NativeBackedProcInterface, BaseProcessInterface
{
	public function __construct(
		private readonly mixed $native,
		private readonly ?ProcessPipesInterface $pipes = null,
	) {
	}

	public static function run(ExecuteSpec $spec, Option $option): ?ExecuteProcessInterface
	{
		$useDirectArgv = $option->mode === ExecuteMode::Direct
			&& $spec->argv !== null
			&& !$spec->isPipeline;

		$command = $useDirectArgv ? $spec->argv : $spec->shell;
		$pipes = [];

		$native = Native::call('proc_open', [
			$command,
			self::toNativeDescriptors(self::buildDescriptors($option)),
			&$pipes,
			$option->cwd,
			$option->env,
			$useDirectArgv ? ['bypass_shell' => true] : [],
		]);

		if (!self::isNativeProcResource($native)) {
			return null;
		}

		return new self($native, self::pipesFromNativeArray($pipes));
	}

	public function getHandle(): ProcessHandleInterface
	{
		return new NativeProcHandle($this->native);
	}

	public function getPipes(): ?ProcessPipesInterface
	{
		return $this->pipes;
	}

	public function getPrimaryStream(): ?StreamInterface
	{
		return $this->pipes?->getPrimaryStream();
	}

	public function isRunning(): bool
	{
		return $this->getStatus()->isRunning();
	}

	public function getStatus(): ProcessStatus
	{
		if (!self::isNativeProcResource($this->native)) {
			return ProcessStatus::unknown();
		}

		$status = Native::call('proc_get_status', [$this->native]);

		return ProcessStatus::fromProcArray(\is_array($status) ? $status : []);
	}

	public function kill(int $signal = 15): bool
	{
		if (!self::isNativeProcResource($this->native)) {
			return false;
		}

		return (bool) Native::call('proc_terminate', [$this->native, $signal]);
	}

	public function close(): int
	{
		if (!self::isNativeProcResource($this->native)) {
			return -1;
		}

		$this->pipes?->release();

		return (int) Native::call('proc_close', [$this->native]);
	}

	public function getNativeResource(): mixed
	{
		return self::isNativeProcResource($this->native) ? $this->native : null;
	}

	public function isClosed(): bool
	{
		return !self::isNativeProcResource($this->native);
	}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	{
		return self::isNativeProcResource($this->native);
	}

	public function shouldReleaseHandlerWhenResourceDestroyed(): bool
	{
		return true;
	}

	private static function isNativeProcResource(mixed $native): bool
	{
		return \is_resource($native)
			|| (\is_object($native) && $native instanceof \Resource);
	}

	/** @return array<int, ProcessIoDescriptorInterface> */
	private static function buildDescriptors(Option $option): array
	{
		$descriptors = [];

		if ($option->stdinPipe) {
			$descriptors[0] = new ProcessPipeDescriptor('r');
		}

		if ($option->captureStdout || $option->stdoutPrint) {
			$descriptors[1] = $option->stdoutPrint && !$option->captureStdout
				? new ProcessFileDescriptor('php://stdout', 'w')
				: new ProcessPipeDescriptor('w');
		}

		if ($option->mergeStderrToStdout && isset($descriptors[1])) {
			$descriptors[2] = new ProcessRedirectDescriptor(1);
		} elseif ($option->captureStderr || $option->stderrPrint) {
			$descriptors[2] = $option->stderrPrint && !$option->captureStderr
				? new ProcessFileDescriptor('php://stderr', 'w')
				: new ProcessPipeDescriptor('w');
		}

		if ($descriptors === []) {
			$descriptors[1] = new ProcessPipeDescriptor('w');
		}

		return $descriptors;
	}

	/**
	 * @param array<int, ProcessIoDescriptorInterface> $descriptors
	 * @return array<int, list<string|int>>
	 */
	private static function toNativeDescriptors(array $descriptors): array
	{
		$native = [];

		foreach ($descriptors as $index => $descriptor) {
			$native[$index] = match (true) {
				$descriptor instanceof ProcessPipeDescriptor => ['pipe', $descriptor->mode],
				$descriptor instanceof ProcessFileDescriptor => ['file', $descriptor->path, $descriptor->mode],
				$descriptor instanceof ProcessRedirectDescriptor => ['redirect', $descriptor->targetFd],
				default => throw new \InvalidArgumentException('unsupported process IO descriptor'),
			};
		}

		return $native;
	}

	/**
	 * @param array<int, mixed> $pipes
	 */
	private static function pipesFromNativeArray(array $pipes): ProcessPipes
	{
		return new ProcessPipes(
			isset($pipes[0]) && ResourceStream::isPhpStreamHandle($pipes[0]) ? ResourceStream::of($pipes[0]) : null,
			isset($pipes[1]) && ResourceStream::isPhpStreamHandle($pipes[1]) ? ResourceStream::of($pipes[1]) : null,
			isset($pipes[2]) && ResourceStream::isPhpStreamHandle($pipes[2]) ? ResourceStream::of($pipes[2]) : null,
		);
	}
}

/** Native proc resource adapter для {@see ProcessHandleInterface}. */
final class NativeProcHandle implements ProcessHandleInterface
{
	public function __construct(
		private readonly mixed $native,
	) {
	}

	public function isValid(): bool
	{
		return \is_resource($this->native)
			|| (\is_object($this->native) && $this->native instanceof \Resource);
	}

	public function getRegistryKey(): int
	{
		if (!$this->isValid()) {
			return -1;
		}

		return \is_object($this->native) ? \spl_object_id($this->native) : (int) $this->native;
	}

	public function procClose(): int
	{
		if (!$this->isValid()) {
			return -1;
		}

		return (int) Native::call('proc_close', [$this->native]);
	}

	public function procGetStatus(): array
	{
		if (!$this->isValid()) {
			return [];
		}

		$status = Native::call('proc_get_status', [$this->native]);

		return \is_array($status) ? $status : [];
	}

	public function procTerminate(int $signal = 15): bool
	{
		if (!$this->isValid()) {
			return false;
		}

		return (bool) Native::call('proc_terminate', [$this->native, $signal]);
	}
}
