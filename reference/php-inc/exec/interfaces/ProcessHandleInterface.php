<?php
declare(strict_types=1);

namespace raidkon\unified\exec\interfaces;

/**
 * Opaque handle дочернего процесса (портативный контракт).
 */
interface ProcessHandleInterface
{
	public function isValid(): bool;

	/** Ключ для внутреннего registry платформенного bridge. */
	public function getRegistryKey(): int;

	public function procClose(): int;

	/** @return array<string, mixed> */
	public function procGetStatus(): array;

	public function procTerminate(int $signal = 15): bool;
}
