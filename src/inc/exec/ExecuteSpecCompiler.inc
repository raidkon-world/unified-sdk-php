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
	{
		return self::compile(\trim($raw));
	}

	/** @param list<string> $argv */
	public static function fromArgv(array $argv): ExecuteSpec
	{
		if ($argv === []) {
			throw new CommandException('empty argv');
		}

		return self::compile(CommandParser::buildArgv($argv), $argv);
	}

	/**
	 * @param list<string>|null $directArgv исходный argv для Direct-режима (только simple command)
	 */
	private static function compile(string $raw, ?array $directArgv = null): ExecuteSpec
	{
		$tree = CommandTree::parse($raw);
		$flags = self::analyze($tree);
		$shell = CommandParser::requiresNativeShell($raw) ? $raw : $tree->build();
		$argv = (!$flags['isPipeline'] && !$flags['isCompound'] && $tree instanceof ExecuteCommand)
			? ($directArgv ?? $tree->argv)
			: null;

		return new ExecuteSpec(
			raw: $raw,
			argv: $argv,
			shell: $shell,
			parsed: $tree,
			isPipeline: $flags['isPipeline'],
			isCompound: $flags['isCompound'],
		);
	}

	/**
	 * @return array{isPipeline: bool, isCompound: bool}
	 */
	private static function analyze(ExecutePart $part): array
	{
		$isPipeline = false;
		$isCompound = false;

		if (!$part instanceof ExecuteCombinate) {
			return ['isPipeline' => false, 'isCompound' => false];
		}

		foreach ($part->parts as $child) {
			if ($child instanceof ExecuteOperator) {
				if ($child->raw === '|') {
					$isPipeline = true;
				}
				if ($child->raw === '&&' || $child->raw === '||') {
					$isCompound = true;
				}
				continue;
			}

			if ($child instanceof ExecuteCombinate) {
				$sub = self::analyze($child);
				$isPipeline = $isPipeline || $sub['isPipeline'];
				$isCompound = $isCompound || $sub['isCompound'];
			}
		}

		return ['isPipeline' => $isPipeline, 'isCompound' => $isCompound];
	}
}
