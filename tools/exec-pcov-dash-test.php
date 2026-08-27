<?php
declare(strict_types=1);

/**
 * Pcov dash argv regression (reference/php-inc parser). Dev-only.
 */
$ref = \dirname(__DIR__) . '/reference/php-inc/';
require $ref . 'exceptions/exceptions.inc';
require $ref . 'exceptions/Rule.php';

foreach ([
	'exec/Option.inc',
	'exec/parser/RunType.inc',
	'exec/parser/ExecutePartType.inc',
	'exec/parser/ExecutePart.inc',
	'exec/parser/ExecuteOperator.inc',
	'exec/parser/ExecuteCombinate.inc',
	'exec/parser/CommandParser.inc',
	'exec/parser/ExecuteParser.inc',
	'exec/parser/ExecuteCommand.inc',
	'exec/interfaces/ParseCommandInterface.php',
	'exec/parser/php/ArgvParser.inc',
	'exec/parser/php/Command.inc',
	'exec/parser/php/ParserCommand.inc',
	'exec/parser/ParseCommandRegistry.inc',
	'exec/parser/CommandTree.inc',
] as $file) {
	require $ref . $file;
}

use raidkon\unified\exec\parser\CommandTree;
use raidkon\unified\exec\parser\ParseCommandRegistry;
use raidkon\unified\exec\parser\RunType;
use raidkon\unified\exec\parser\php\Command;

ParseCommandRegistry::register(...ParseCommandRegistry::defaultParsers());

$raw = '/usr/local/bin/php -d pcov.enabled=1 -d pcov.initial.files=64 -d pcov.initial.memory=65336 -- test';
$cmd = CommandTree::parse($raw);

\assert($cmd instanceof Command);
\assert($cmd->exec === '/usr/local/bin/php');
\assert($cmd->real_exec === '/usr/local/bin/php');
\assert($cmd->run_type === RunType::CMD);
\assert($cmd->ini_sets === [
	'pcov.enabled' => '1',
	'pcov.initial.files' => '64',
	'pcov.initial.memory' => '65336',
]);
\assert($cmd->run_script === 'test');
\assert($cmd->any_argv === []);
\assert($cmd->argv === [
	'/usr/local/bin/php',
	'-d', 'pcov.enabled=1',
	'-d', 'pcov.initial.files=64',
	'-d', 'pcov.initial.memory=65336',
	'--', 'test',
]);

echo "exec-pcov-dash-test: OK\n";
