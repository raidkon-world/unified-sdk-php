<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

use raidkon\unified\exceptions\exec\ParseException;

/**
 * Разбор shell-строки в дерево {@see ExecutePart}.
 *
 * Приоритет как в bash: `|` выше `&&` / `||` (слева направо на одном уровне).
 *
 * ExecuteParser::parse('cmd1 | cmd2 && cmd3');
 * // ExecuteCombinate с вложенным pipe и Operator('&&')
 */
final class ExecuteParser
{
	private const LOGIC_OPERATORS = ['&&', '||'];

	private const PIPE_OPERATOR = '|';

	public static function parse(string $command): ExecutePart
	 {}

	/**
	 * @param list<string> $tokens чередование: сегмент команды, оператор, сегмент, …
	 *
	 * @return list<string>
	 */
	private static function scan(string $input): array
	 {}

	/**
	 * @param list<string> $tokens
	 */
	private static function parseLogic(array $tokens, int &$index): ExecutePart
	 {}

	/**
	 * @param list<string> $tokens
	 */
	private static function parsePipe(array $tokens, int &$index): ExecutePart
	 {}

	private static function isOperator(string $token): bool
	 {}

	private static function joinPartsRaw(ExecutePart $left, string $operator, ExecutePart $right): string
	 {}
}
