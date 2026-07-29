<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

abstract class ExecutePart
{
	public function __construct(
		public string $raw,
		public ExecutePartType $type,
	) {
	}

	abstract public function build(): string;
}
