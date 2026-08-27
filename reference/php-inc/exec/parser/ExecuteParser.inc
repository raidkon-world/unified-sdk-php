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
	{
		$command = \trim($command);
		if ($command === '') {
			throw new ParseException('empty command');
		}

		$tokens = self::scan($command);
		if ($tokens === []) {
			throw new ParseException('empty command');
		}

		$index = 0;
		$part = self::parseLogic($tokens, $index);
		if ($index < \count($tokens)) {
			throw new ParseException('unexpected token: ' . $tokens[$index]);
		}

		return $part;
	}

	/**
	 * @param list<string> $tokens чередование: сегмент команды, оператор, сегмент, …
	 *
	 * @return list<string>
	 */
	private static function scan(string $input): array
	{
		$out = [];
		$buf = '';
		$len = \strlen($input);
		$i = 0;
		$quote = null;

		$flush = static function () use (&$buf, &$out): void {
			$segment = \trim($buf);
			if ($segment !== '') {
				$out[] = $segment;
			}
			$buf = '';
		};

		while ($i < $len) {
			$ch = $input[$i];

			if ($quote !== null) {
				$buf .= $ch;
				if ($ch === '\\' && $quote === '"' && $i + 1 < $len) {
					$buf .= $input[$i + 1];
					$i += 2;
					continue;
				}
				if ($ch === $quote) {
					$quote = null;
				}
				$i++;
				continue;
			}

			if ($ch === '"' || $ch === "'") {
				$quote = $ch;
				$buf .= $ch;
				$i++;
				continue;
			}

			foreach (['&&', '||', self::PIPE_OPERATOR] as $operator) {
				$opLen = \strlen($operator);
				if ($i + $opLen <= $len && \substr($input, $i, $opLen) === $operator) {
					$flush();
					$out[] = $operator;
					$i += $opLen;
					continue 2;
				}
			}

			$buf .= $ch;
			$i++;
		}

		$flush();

		return $out;
	}

	/**
	 * @param list<string> $tokens
	 */
	private static function parseLogic(array $tokens, int &$index): ExecutePart
	{
		$left = self::parsePipe($tokens, $index);

		while ($index < \count($tokens) && \in_array($tokens[$index], self::LOGIC_OPERATORS, true)) {
			$operator = $tokens[$index++];
			$right = self::parsePipe($tokens, $index);
			$left = new ExecuteCombinate(
				self::joinPartsRaw($left, $operator, $right),
				[$left, new ExecuteOperator($operator), $right],
			);
		}

		return $left;
	}

	/**
	 * @param list<string> $tokens
	 */
	private static function parsePipe(array $tokens, int &$index): ExecutePart
	{
		if ($index >= \count($tokens) || self::isOperator($tokens[$index])) {
			throw new ParseException('expected command segment');
		}

		$left = new ExecuteCommand($tokens[$index++]);

		while ($index < \count($tokens) && $tokens[$index] === self::PIPE_OPERATOR) {
			$operator = $tokens[$index++];
			if ($index >= \count($tokens) || self::isOperator($tokens[$index])) {
				throw new ParseException('expected command segment after pipe');
			}
			$right = new ExecuteCommand($tokens[$index++]);
			$left = new ExecuteCombinate(
				self::joinPartsRaw($left, $operator, $right),
				[$left, new ExecuteOperator($operator), $right],
			);
		}

		return $left;
	}

	private static function isOperator(string $token): bool
	{
		return $token === self::PIPE_OPERATOR
			|| \in_array($token, self::LOGIC_OPERATORS, true);
	}

	private static function joinPartsRaw(ExecutePart $left, string $operator, ExecutePart $right): string
	{
		return $left->raw . ' ' . $operator . ' ' . $right->raw;
	}
}
