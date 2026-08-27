<?php
declare(strict_types=1);

namespace raidkon\unified\exec\interfaces;

use raidkon\unified\exec\parser\ExecuteCommand;

interface ParseCommandInterface
{
	public function isOwn(ExecuteCommand $cmd): bool;

	public function parseCmd(ExecuteCommand $cmd): ExecuteCommand;
}
