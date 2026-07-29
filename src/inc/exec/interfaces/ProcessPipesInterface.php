<?php
declare(strict_types=1);

namespace raidkon\unified\exec\interfaces;

use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * Stdin/stdout/stderr дескрипторы дочернего процесса (proc_open semantics).
 */
interface ProcessPipesInterface
{
	public function setStdin(StreamInterface $stream): void;

	public function setStdout(StreamInterface $stream): void;

	public function setStderr(StreamInterface $stream): void;

	public function getStdin(): ?StreamInterface;

	public function getStdout(): ?StreamInterface;

	public function getStderr(): ?StreamInterface;

	public function hasStdin(): bool;

	public function hasStdout(): bool;

	public function hasStderr(): bool;

	/** Основной IO-поток: stdout, иначе stdin (popen-семантика). */
	public function getPrimaryStream(): ?StreamInterface;

	/** @return array<int, StreamInterface> */
	public function toProcArray(): array;

	/** @return array<int, StreamInterface> */
	public function toExportProcArray(): array;
}
