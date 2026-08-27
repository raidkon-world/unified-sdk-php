<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

class ExecuteOperator extends ExecutePart
{
	public function __construct(string $raw)
	{
		parent::__construct($raw, ExecutePartType::OPERATOR);
	}

	public function build(): string
	{
		return $this->raw;
	}
}
