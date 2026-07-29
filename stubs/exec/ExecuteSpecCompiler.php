<?php
declare(strict_types=1);

namespace raidkon\unified\exec;

use raidkon\unified\exceptions\exec\CommandException;
use raidkon\unified\exec\parser\CommandParser;
use raidkon\unified\exec\parser\CommandTree;
use raidkon\unified\exec\parser\ExecuteCombinate;
use raidkon\unified\exec\parser\ExecuteCommand;
use raidkon\unified\exec\parser\ExecuteOperator;
use raidkon\unified\exec\parser\ExecutePart;

/** Компилятор: вход (string / argv) → {@see ExecuteSpec}. */
final class ExecuteSpecCompiler
{
	public static function fromString(string $raw): ExecuteSpec
	 {}

	/** @param list<string> $argv */
	public static function fromArgv(array $argv): ExecuteSpec
	 {}

	/**
	 * @param list<string>|null $directArgv исходный argv для Direct-режима (только simple command)
	 */
	private static function compile(string $raw, ?array $directArgv = null): ExecuteSpec
	 {}

	/**
	 * @return array{isPipeline: bool, isCompound: bool}
	 */
	private static function analyze(ExecutePart $part): array
	 {}
}
