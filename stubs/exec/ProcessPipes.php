<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\interfaces\ProcessPipesInterface;
use raidkon\unified\polyfill\stream\ResourceStream;
use raidkon\unified\stream\interfaces\StreamInterface;

final class ProcessPipes implements ProcessPipesInterface
{
	public function __construct(
		private ?StreamInterface $stdin = null,
		private ?StreamInterface $stdout = null,
		private ?StreamInterface $stderr = null,
	)  {}

	public function setStdin(StreamInterface $stream): void
	 {}

	public function setStdout(StreamInterface $stream): void
	 {}

	public function setStderr(StreamInterface $stream): void
	 {}

	public function getStdin(): ?StreamInterface
	 {}

	public function getStdout(): ?StreamInterface
	 {}

	public function getStderr(): ?StreamInterface
	 {}

	public function hasStdin(): bool
	 {}

	public function hasStdout(): bool
	 {}

	public function hasStderr(): bool
	 {}

	public function getPrimaryStream(): ?StreamInterface
	 {}

	/** @return array<int, StreamInterface> активные (не eof) pipe для orphan registry */
	public function toProcArray(): array
	 {}

	/** @return array<int, StreamInterface> все настроенные pipe для proc_open export */
	public function toExportProcArray(): array
	 {}

	private function isActive(?StreamInterface $stream): bool
	 {}

	/** Release pipe handles without fclose (userland/proc_close already closed them). */
	public function release(): void
	 {}
}
