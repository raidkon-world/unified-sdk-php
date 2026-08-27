<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser;

/** Единая точка входа слоя разбора shell-команд. */
final class CommandTree
{
	public static function parse(string $raw): ExecutePart
	{
		ParseCommandRegistry::tryAutoRegisterDefaults();

		return ParseCommandRegistry::parse(ExecuteParser::parse(\trim($raw)));
	}
}
