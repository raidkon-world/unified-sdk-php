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
	{
		parent::__construct($raw);

		$layout = ArgvParser::parse($this);
		$this->run_script = $layout['run_script'];
		$this->ini_sets = $layout['ini_sets'];
		$this->flags = $layout['flags'];
		$this->any_argv = $layout['any_argv'];
		$this->inline_code = $layout['inline_code'];
	}

	public static function fromCommand(ExecuteCommand $cmd): self
	{
		if ($cmd instanceof self) {
			return $cmd;
		}

		return new self($cmd->raw);
	}

	public function build(): string
	{
		/** @var list<string> $argv */
		$argv = [$this->exec];

		foreach ($this->ini_sets as $key => $value) {
			if ($value === '') {
				$argv[] = '-d';
				$argv[] = $key;
				continue;
			}

			$argv[] = '-d';
			$argv[] = $key . '=' . $value;
		}

		foreach ($this->flags as $flag) {
			$argv[] = $flag;
		}

		if ($this->inline_code !== null) {
			$argv[] = '-r';
			$argv[] = $this->inline_code;
		} elseif ($this->run_script !== null && $this->run_script !== $this->exec) {
			$argv[] = $this->run_script;
		}

		foreach ($this->any_argv as $arg) {
			$argv[] = $arg;
		}

		return CommandParser::buildArgv($argv);
	}
}
