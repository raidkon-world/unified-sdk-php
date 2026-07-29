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
	)  {}

	public static function run(ExecuteSpec $spec, Option $option): ?ExecuteProcessInterface
	 {}

	public function getHandle(): ProcessHandleInterface
	 {}

	public function getPipes(): ?ProcessPipesInterface
	 {}

	public function getPrimaryStream(): ?StreamInterface
	 {}

	public function isRunning(): bool
	 {}

	public function getStatus(): ProcessStatus
	 {}

	public function kill(int $signal = 15): bool
	 {}

	public function close(): int
	 {}

	public function getNativeResource(): mixed
	 {}

	public function isClosed(): bool
	 {}

	public function shouldCloseHandlerWhenResourceCloses(): bool
	 {}

	public function shouldReleaseHandlerWhenResourceDestroyed(): bool
	 {}

	private static function isNativeProcResource(mixed $native): bool
	 {}

	/** @return array<int, ProcessIoDescriptorInterface> */
	private static function buildDescriptors(Option $option): array
	 {}

	/**
	 * @param array<int, ProcessIoDescriptorInterface> $descriptors
	 * @return array<int, list<string|int>>
	 */
	private static function toNativeDescriptors(array $descriptors): array
	 {}

	/**
	 * @param array<int, mixed> $pipes
	 */
	private static function pipesFromNativeArray(array $pipes): ProcessPipes
	 {}
}

/** Native proc resource adapter для {@see ProcessHandleInterface}. */
final class NativeProcHandle implements ProcessHandleInterface
{
	public function __construct(
		private readonly mixed $native,
	)  {}

	public function isValid(): bool
	 {}

	public function getRegistryKey(): int
	 {}

	public function procClose(): int
	 {}

	public function procGetStatus(): array
	 {}

	public function procTerminate(int $signal = 15): bool
	 {}
}
