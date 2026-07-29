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
	{
		$argv = $cmd->argv;
		if ($argv === []) {
			return self::emptyLayout();
		}

		if (self::isShebangScript($cmd)) {
			return self::parseShebang($argv);
		}

		return self::parsePhpCli(\array_slice($argv, 1));
	}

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
	{
		$layout = self::emptyLayout();
		$layout['run_script'] = $argv[0];

		return self::parseTail(\array_slice($argv, 1), $layout);
	}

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
	{
		return self::parseTail($tokens, self::emptyLayout());
	}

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
	{
		while ($tokens !== []) {
			$token = $tokens[0];

			// После пути к скрипту оставшиеся токены — argv скрипта (composer -s dev, phpunit --filter …).
			if ($layout['run_script'] !== null) {
				$layout['any_argv'] = \array_merge($layout['any_argv'], $tokens);

				return $layout;
			}

			if ($token === '--') {
				\array_shift($tokens);
				// `php -- args` feeds stdin; args are script argv, not a script path.
				$layout['any_argv'] = \array_merge($layout['any_argv'], $tokens);

				return $layout;
			}

			if (\str_starts_with($token, '--')) {
				\array_shift($tokens);
				if (self::isDefineOption($token)) {
					self::applyIniDirective($layout['ini_sets'], self::extractDefineValue($token, $tokens));
					continue;
				}

				if ($tokens !== [] && !\str_starts_with($tokens[0], '-')) {
					$layout['flags'][] = $token;
					$layout['flags'][] = \array_shift($tokens);
					continue;
				}

				$layout['flags'][] = $token;
				continue;
			}

			if (\str_starts_with($token, '-') && $token !== '-') {
				\array_shift($tokens);

				if ($token === '-d') {
					if ($tokens === [] || \str_starts_with($tokens[0], '-')) {
						$layout['flags'][] = '-d';
						continue;
					}
					self::applyIniDirective($layout['ini_sets'], \array_shift($tokens));
					continue;
				}

				if ($token === '-r') {
					$layout['inline_code'] = $tokens !== [] && !\str_starts_with($tokens[0], '-')
						? \array_shift($tokens)
						: null;
					continue;
				}

				if ($token === '-f') {
					if ($tokens !== [] && !\str_starts_with($tokens[0], '-')) {
						$layout['run_script'] = \array_shift($tokens);
					} else {
						$layout['flags'][] = '-f';
					}
					continue;
				}

				if (\in_array($token, ['-c', '-B'], true)) {
					$layout['flags'][] = $token;
					if ($tokens !== [] && !\str_starts_with($tokens[0], '-')) {
						$layout['flags'][] = \array_shift($tokens);
					}
					continue;
				}

				if (\strlen($token) > 2 && $token[1] !== '-') {
					for ($i = 1, $max = \strlen($token); $i < $max; $i++) {
						$layout['flags'][] = '-' . $token[$i];
					}
					continue;
				}

				$layout['flags'][] = $token;
				continue;
			}

			$value = \array_shift($tokens);
			if ($layout['run_script'] === null) {
				$layout['run_script'] = $value;
				continue;
			}

			$layout['any_argv'][] = $value;
		}

		return $layout;
	}

	private static function isShebangScript(ExecuteCommand $cmd): bool
	{
		return self::isPhpBinary($cmd->real_exec) && !self::isPhpBinary($cmd->exec);
	}

	private static function isPhpBinary(string $name): bool
	{
		if ($name === '') {
			return false;
		}

		$base = \basename($name);
		if ($base === 'php') {
			return true;
		}

		if (\str_ends_with($base, '-php')) {
			return true;
		}

		return \preg_match('/^php\d/', $base) === 1;
	}

	private static function isDefineOption(string $token): bool
	{
		return $token === '--define' || \str_starts_with($token, '--define=');
	}

	/**
	 * @param list<string> $tokens
	 */
	private static function extractDefineValue(string $token, array &$tokens): string
	{
		if (\str_contains($token, '=')) {
			return \explode('=', $token, 2)[1];
		}

		return $tokens !== [] && !\str_starts_with($tokens[0], '-')
			? \array_shift($tokens)
			: '';
	}

	/** @param array<string, string> $iniSets */
	private static function applyIniDirective(array &$iniSets, string $directive): void
	{
		if (\str_contains($directive, '=')) {
			[$key, $value] = \explode('=', $directive, 2);
			$iniSets[$key] = $value;

			return;
		}

		$iniSets[$directive] = '';
	}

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
	{
		return [
			'run_script' => null,
			'ini_sets' => [],
			'flags' => [],
			'any_argv' => [],
			'inline_code' => null,
		];
	}
}
