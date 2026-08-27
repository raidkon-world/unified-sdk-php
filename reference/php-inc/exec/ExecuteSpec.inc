<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exec\parser\ExecutePart;

/**
 * Runtime-DTO: готовая к запуску команда (shell / argv).
 *
 * Создаётся только через {@see ExecuteSpecCompiler}.
 */
final class ExecuteSpec
{
	/**
	 * @param list<string>|null $argv argv первого процесса (только simple command, без | / && / ||)
	 */
	public function __construct(
		public readonly string $raw,
		public readonly ?array $argv,
		public readonly string $shell,
		public readonly ExecutePart $parsed,
		public readonly bool $isPipeline = false,
		public readonly bool $isCompound = false,
	) {
	}
}
