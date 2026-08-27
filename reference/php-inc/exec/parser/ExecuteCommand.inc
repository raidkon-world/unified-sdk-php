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
	{
		$this->argv = CommandParser::parse($raw);
		$this->exec = $this->argv[0];
		$resolved = CommandParser::resolveRealExec($this->exec);
		$this->real_exec = $resolved['real_exec'];
		$this->run_type = CommandParser::detectRunType($this->argv, $resolved['via_shebang']);
		parent::__construct($raw, ExecutePartType::COMMAND);
	}

	public function build(): string
	{
		return CommandParser::buildArgv($this->argv);
	}
}
