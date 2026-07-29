<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser\php;

use raidkon\unified\exec\parser\CommandParser;
use raidkon\unified\exec\parser\ExecuteCommand;

/** {@see ExecuteCommand}, суженный до PHP-вызова с разобранными частями argv. */
class Command extends ExecuteCommand
{
	public ?string $run_script;

	/** @var array<string, string> */
	public array $ini_sets;

	/** @var list<string> */
	public array $flags;

	/** @var list<string> */
	public array $any_argv;

	public ?string $inline_code;

	public function __construct(string $raw)
	 {}

	public static function fromCommand(ExecuteCommand $cmd): self
	 {}

	public function build(): string
	 {}
}
