<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class PackSession
{
	/** @var array<string, string> */
	private array $staged = [];

	public function __construct(
		private bool $active = true,
	) {
	}

	public function isActive(): bool
	{
		return $this->active;
	}

	public function stage(string $internalPath, string $data): void
	{
		$this->staged[$internalPath] = $data;
	}

	/** @return list<string> */
	public function sortedPaths(): array
	{
		$paths = \array_keys($this->staged);
		\sort($paths);

		return $paths;
	}

	public function take(string $internalPath): string
	{
		return $this->staged[$internalPath];
	}

	public function close(): void
	{
		$this->active = false;
		$this->staged = [];
	}
}
