<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

class ExecuteCombinate extends ExecutePart
{
	/**
	 * @param list<ExecutePart> $parts
	 */
	public function __construct(string $raw, public array $parts)
	 {}

	public function build(): string
	 {}
}
