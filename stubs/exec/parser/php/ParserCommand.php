<?php
declare(strict_types=1);

namespace raidkon\unified\exec\parser\php;

use raidkon\unified\exec\interfaces\ParseCommandInterface;
use raidkon\unified\exec\parser\ExecuteCommand;

final class ParserCommand implements ParseCommandInterface
{
	public function isOwn(ExecuteCommand $cmd): bool
	 {}

	public function parseCmd(ExecuteCommand $cmd): ExecuteCommand
	 {}

	private static function isPhpBinary(string $name): bool
	 {}
}
