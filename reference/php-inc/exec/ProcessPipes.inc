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
	) {
	}

	public function setStdin(StreamInterface $stream): void
	{
		$this->stdin = $stream;
	}

	public function setStdout(StreamInterface $stream): void
	{
		$this->stdout = $stream;
	}

	public function setStderr(StreamInterface $stream): void
	{
		$this->stderr = $stream;
	}

	public function getStdin(): ?StreamInterface
	{
		return $this->stdin;
	}

	public function getStdout(): ?StreamInterface
	{
		return $this->stdout;
	}

	public function getStderr(): ?StreamInterface
	{
		return $this->stderr;
	}

	public function hasStdin(): bool
	{
		return $this->isActive($this->stdin);
	}

	public function hasStdout(): bool
	{
		return $this->isActive($this->stdout);
	}

	public function hasStderr(): bool
	{
		return $this->isActive($this->stderr);
	}

	public function getPrimaryStream(): ?StreamInterface
	{
		if ($this->hasStdout()) {
			return $this->stdout;
		}

		if ($this->hasStdin()) {
			return $this->stdin;
		}

		return null;
	}

	/** @return array<int, StreamInterface> активные (не eof) pipe для orphan registry */
	public function toProcArray(): array
	{
		$out = [];
		if ($this->stdin !== null && $this->isActive($this->stdin)) {
			$out[0] = $this->stdin;
		}
		if ($this->stdout !== null && $this->isActive($this->stdout)) {
			$out[1] = $this->stdout;
		}
		if ($this->stderr !== null && $this->isActive($this->stderr)) {
			$out[2] = $this->stderr;
		}

		return $out;
	}

	/** @return array<int, StreamInterface> все настроенные pipe для proc_open export */
	public function toExportProcArray(): array
	{
		$out = [];
		if ($this->stdin !== null) {
			$out[0] = $this->stdin;
		}
		if ($this->stdout !== null) {
			$out[1] = $this->stdout;
		}
		if ($this->stderr !== null) {
			$out[2] = $this->stderr;
		}

		return $out;
	}

	private function isActive(?StreamInterface $stream): bool
	{
		return $stream !== null && !$stream->eof();
	}

	/** Release pipe handles without fclose (userland/proc_close already closed them). */
	public function release(): void
	{
		foreach ([$this->stdin, $this->stdout, $this->stderr] as $stream) {
			if ($stream === null) {
				continue;
			}
			if ($stream instanceof ResourceStream) {
				$stream->release();
			} elseif (\method_exists($stream, 'release')) {
				$stream->release();
			}
		}
		$this->stdin = null;
		$this->stdout = null;
		$this->stderr = null;
	}
}
