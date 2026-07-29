<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

/** Один сегмент shell-команды (лист дерева разбора). */
class ExecuteCommand extends ExecutePart
{
	/** @var list<string> */
	public array $argv;

	public string $exec;

	public string $real_exec;

	public RunType $run_type;

	public function __construct(string $raw)
	 {}

	public function build(): string
	 {}
}
