<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

use raidkon\unified\exec\interfaces\ParseCommandInterface;
use raidkon\unified\exec\parser\php\ParserCommand;

final class ParseCommandRegistry
{
	/** @var list<ParseCommandInterface> */
	private static array $parsers = [];

	private static bool $defaultsRegistered = false;

	public static function register(ParseCommandInterface ...$parser): void
	{
		foreach ($parser as $item) {
			self::$parsers[] = $item;
		}
	}

	public static function unregister(ParseCommandInterface ...$parser): void
	{
		foreach ($parser as $item) {
			self::$parsers = \array_values(\array_filter(
				self::$parsers,
				static fn (ParseCommandInterface $registered): bool => $registered !== $item,
			));
		}
	}

	/** @return list<ParseCommandInterface> */
	public static function defaultParsers(): array
	{
		return [
			new ParserCommand(),
		];
	}

	public static function clearAll(): void
	{
		self::$parsers = [];
		self::$defaultsRegistered = false;
	}

	public static function tryAutoRegisterDefaults(): void
	{
		if (self::$defaultsRegistered) {
			return;
		}

		$flag = \ini_get('exec.auto_registration_default_parser');
		if (!self::iniFlagEnabled($flag === false ? '' : (string) $flag)) {
			return;
		}

		self::register(...self::defaultParsers());
		self::$defaultsRegistered = true;
	}

	private static function iniFlagEnabled(string $value): bool
	{
		if ($value === '' || $value === '0') {
			return false;
		}

		return \strcasecmp($value, 'off') !== 0
			&& \strcasecmp($value, 'false') !== 0;
	}

	public static function parse(ExecutePart $part): ExecutePart
	{
		if (self::$parsers === []) {
			return $part;
		}

		return match ($part->type) {
			ExecutePartType::COMMAND => self::parseCommand($part),
			ExecutePartType::COMBINATE => self::parseCombinate($part),
			ExecutePartType::OPERATOR => $part,
		};
	}

	private static function parseCommand(ExecutePart $part): ExecutePart
	{
		if (!$part instanceof ExecuteCommand) {
			return $part;
		}

		foreach (self::$parsers as $parser) {
			if ($parser->isOwn($part)) {
				return $parser->parseCmd($part);
			}
		}

		return $part;
	}

	private static function parseCombinate(ExecutePart $part): ExecutePart
	{
		if (!$part instanceof ExecuteCombinate) {
			return $part;
		}

		$parts = [];
		foreach ($part->parts as $child) {
			$parts[] = self::parse($child);
		}

		return new ExecuteCombinate($part->raw, $parts);
	}
}
