<?php
declare(strict_types=1);

use raidkon\unified\exec\parser\ParseCommandRegistry;

function raidkon_unified_exec_try_ini_auto_register_parsers(): void
{
	ParseCommandRegistry::tryAutoRegisterDefaults();
}
