<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser\php;

use raidkon\unified\exec\parser\ExecuteCommand;

/** Разбор argv PHP-вызова в структурированные части. */
final class ArgvParser
{
	/**
	 * @return array{
	 *     run_script: ?string,
	 *     ini_sets: array<string, string>,
	 *     flags: list<string>,
	 *     any_argv: list<string>,
	 *     inline_code: ?string,
	 * }
	 */
	public static function parse(ExecuteCommand $cmd): array
	 {}

	/**
	 * @param list<string> $argv
	 *
	 * @return array{
	 *     run_script: ?string,
	 *     ini_sets: array<string, string>,
	 *     flags: list<string>,
	 *     any_argv: list<string>,
	 *     inline_code: ?string,
	 * }
	 */
	private static function parseShebang(array $argv): array
	 {}

	/**
	 * @param list<string> $tokens
	 *
	 * @return array{
	 *     run_script: ?string,
	 *     ini_sets: array<string, string>,
	 *     flags: list<string>,
	 *     any_argv: list<string>,
	 *     inline_code: ?string,
	 * }
	 */
	private static function parsePhpCli(array $tokens): array
	 {}

	/**
	 * @param list<string> $tokens
	 * @param array{
	 *     run_script: ?string,
	 *     ini_sets: array<string, string>,
	 *     flags: list<string>,
	 *     any_argv: list<string>,
	 *     inline_code: ?string,
	 * } $layout
	 *
	 * @return array{
	 *     run_script: ?string,
	 *     ini_sets: array<string, string>,
	 *     flags: list<string>,
	 *     any_argv: list<string>,
	 *     inline_code: ?string,
	 * }
	 */
	private static function parseTail(array $tokens, array $layout): array
	 {}

	private static function isShebangScript(ExecuteCommand $cmd): bool
	 {}

	private static function isPhpBinary(string $name): bool
	 {}

	private static function isDefineOption(string $token): bool
	 {}

	/**
	 * @param list<string> $tokens
	 */
	private static function extractDefineValue(string $token, array &$tokens): string
	 {}

	/** @param array<string, string> $iniSets */
	private static function applyIniDirective(array &$iniSets, string $directive): void
	 {}

	/**
	 * @return array{
	 *     run_script: ?string,
	 *     ini_sets: array<string, string>,
	 *     flags: list<string>,
	 *     any_argv: list<string>,
	 *     inline_code: ?string,
	 * }
	 */
	private static function emptyLayout(): array
	 {}
}
