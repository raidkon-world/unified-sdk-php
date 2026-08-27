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
	{
		$raw = \trim($raw);
		if ($raw === '') {
			throw new ParseException('empty command');
		}

		$argv = self::tokenize($raw);
		if ($argv === []) {
			throw new ParseException('empty command');
		}

		return $argv;
	}

	/** @param list<string> $argv */
	public static function detectRunType(array $argv, bool $viaShebang = false): RunType
	{
		if ($viaShebang) {
			return RunType::SHEBANG;
		}

		return RunType::CMD;
	}

	/**
	 * @return array{real_exec: string, via_shebang: bool}
	 */
	public static function resolveRealExec(string $exec): array
	{
		if ($exec === '' || !\is_file($exec)) {
			return ['real_exec' => $exec, 'via_shebang' => false];
		}

		$handle = @\fopen($exec, 'rb');
		if ($handle === false) {
			return ['real_exec' => $exec, 'via_shebang' => false];
		}

		$line = \fgets($handle);
		\fclose($handle);

		if ($line === false) {
			return ['real_exec' => $exec, 'via_shebang' => false];
		}

		$line = \rtrim($line, "\r\n");
		if ($line === '' || !\str_starts_with($line, '#!')) {
			return ['real_exec' => $exec, 'via_shebang' => false];
		}

		$interpreter = \trim(\substr($line, 2));
		if ($interpreter === '') {
			return ['real_exec' => $exec, 'via_shebang' => false];
		}

		/** @var list<string>|false $parts */
		$parts = \preg_split('/\s+/', $interpreter, -1, PREG_SPLIT_NO_EMPTY);
		if ($parts === false || $parts === []) {
			return ['real_exec' => $exec, 'via_shebang' => false];
		}

		$bin = $parts[0];
		if (\basename($bin) === 'env' && isset($parts[1])) {
			return ['real_exec' => $parts[1], 'via_shebang' => true];
		}

		return ['real_exec' => $bin, 'via_shebang' => true];
	}

	/** @return list<string> */
	public static function tokenize(string $line): array
	{
		$tokens = [];
		$len = \strlen($line);
		$i = 0;

		while ($i < $len) {
			if ($line[$i] === ' ' || $line[$i] === "\t") {
				$i++;
				continue;
			}

			$quote = null;
			if ($line[$i] === '"' || $line[$i] === "'") {
				$quote = $line[$i];
				$i++;
			}

			$buf = '';
			while ($i < $len) {
				$ch = $line[$i];
				if ($quote !== null) {
					if ($ch === $quote) {
						$i++;
						break;
					}
					if ($ch === '\\' && $quote === '"' && $i + 1 < $len) {
						$buf .= $line[$i + 1];
						$i += 2;
						continue;
					}
					$buf .= $ch;
					$i++;
					continue;
				}
				if ($ch === ' ' || $ch === "\t") {
					break;
				}
				if ($ch === '\\' && $i + 1 < $len) {
					$buf .= $line[$i + 1];
					$i += 2;
					continue;
				}
				$buf .= $ch;
				$i++;
			}

			if ($buf !== '') {
				$tokens[] = $buf;
			}
		}

		return $tokens;
	}

	/**
	 * @param list<string> $argv
	 */
	public static function buildArgv(array $argv): string
	{
		if ($argv === []) {
			return '';
		}

		$parts = [];
		foreach ($argv as $token) {
			$parts[] = self::quoteToken($token);
		}

		return \implode(' ', $parts);
	}

	private static function quoteToken(string $token): string
	{
		if ($token === '' || \preg_match('#^[a-zA-Z0-9_./:@%+=,-]+$#', $token) === 1) {
			return $token;
		}

		return "'" . \str_replace("'", "'\\''", $token) . "'";
	}

	/**
	 * Нужен нативный shell (/bin/sh -c), а не разбор в argv: редиректы, ;, &, подстановки и т.п.
	 * ExecuteParser обрабатывает только |, &&, || на верхнем уровне.
	 */
	public static function requiresNativeShell(string $command): bool
	{
		$len = \strlen($command);
		$quote = null;

		for ($i = 0; $i < $len; $i++) {
			$ch = $command[$i];

			if ($quote !== null) {
				if ($ch === '\\' && $quote === '"' && $i + 1 < $len) {
					$i++;
					continue;
				}
				if ($ch === $quote) {
					$quote = null;
				}
				continue;
			}

			if ($ch === '"' || $ch === "'") {
				$quote = $ch;
				continue;
			}

			if ($ch === '>' || $ch === '<' || $ch === ';' || $ch === '|' || $ch === '&' || $ch === '`') {
				return true;
			}

			if ($ch === '$' && $i + 1 < $len && $command[$i + 1] === '(') {
				return true;
			}
		}

		return false;
	}
}
