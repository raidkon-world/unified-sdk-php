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
	 {}

	public static function unregister(ParseCommandInterface ...$parser): void
	 {}

	/** @return list<ParseCommandInterface> */
	public static function defaultParsers(): array
	 {}

	public static function clearAll(): void
	 {}

	public static function tryAutoRegisterDefaults(): void
	 {}

	private static function iniFlagEnabled(string $value): bool
	 {}

	public static function parse(ExecutePart $part): ExecutePart
	 {}

	private static function parseCommand(ExecutePart $part): ExecutePart
	 {}

	private static function parseCombinate(ExecutePart $part): ExecutePart
	 {}
}
