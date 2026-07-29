<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

class ExecuteCombinate extends ExecutePart
{
	/**
	 * @param list<ExecutePart> $parts
	 */
	public function __construct(string $raw, public array $parts)
	{
		parent::__construct($raw, ExecutePartType::COMBINATE);
	}

	public function build(): string
	{
		$out = '';
		foreach ($this->parts as $part) {
			if ($part->type === ExecutePartType::OPERATOR) {
				$out .= ' ' . $part->build() . ' ';
				continue;
			}

			$out .= $part->build();
		}

		return $out;
	}
}
