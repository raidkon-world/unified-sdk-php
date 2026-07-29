<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

use raidkon\unified\exceptions\exec\ParseException;

/** Разбор одного сегмента shell-команды в argv (без |, &&, ||). */
final class CommandParser
{
	/**
	 * @return list<string>
	 */
	public static function parse(string $raw): array
	 {}

	/** @param list<string> $argv */
	public static function detectRunType(array $argv, bool $viaShebang = false): RunType
	 {}

	/**
	 * @return array{real_exec: string, via_shebang: bool}
	 */
	public static function resolveRealExec(string $exec): array
	 {}

	/** @return list<string> */
	public static function tokenize(string $line): array
	 {}

	/**
	 * @param list<string> $argv
	 */
	public static function buildArgv(array $argv): string
	 {}

	private static function quoteToken(string $token): string
	 {}
}
