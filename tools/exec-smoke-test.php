<?php
declare(strict_types=1);

/**
 * Smoke test exec parser (reference/php-inc). Dev-only; runtime — C extension.
 */
$ref = \dirname(__DIR__) . '/reference/php-inc/';
require $ref . 'exceptions/exceptions.inc';
require $ref . 'exceptions/Rule.php';

foreach ([
	'exec/ExecuteMode.inc',
	'exec/SchedulerPriority.inc',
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
	'exec/parser/ExecIniBootstrap.inc',
	'exec/ExecuteSpec.inc',
	'exec/ProcessState.inc',
	'exec/ProcessStatus.inc',
	'exec/ProcessIoDescriptor.inc',
	'exec/interfaces/ProcessHandleInterface.php',
	'polyfill/stream/enums/StreamType.inc',
	'stream/enums/LockOperation.inc',
	'stream/enums/CryptoMethod.inc',
	'polyfill/stream/interfaces/BaseStreamInterface.inc',
	'polyfill/stream/interfaces/NativeBackedStreamInterface.inc',
	'stream/interfaces/StreamInterface.inc',
	'polyfill/stream/interfaces/StreamInterface.inc',
	'stream/interfaces/CryptoMetaInterface.inc',
	'stream/interfaces/SocketStreamInterface.inc',
	'polyfill/stream/interfaces/DirectoryStreamInterface.inc',
	'stream/ProxyStream.inc',
	'polyfill/stream/ResourceStream.inc',
	'exec/interfaces/ProcessPipesInterface.php',
	'exec/ProcessPipes.inc',
	'polyfill/exec/interfaces/BaseProcessInterface.inc',
	'exec/interfaces/ExecuteProcessInterface.php',
	'exec/interfaces/ExecuteResponseInterface.php',
	'exec/ExecuteProcess.inc',
	'exec/ExecuteResponse.inc',
	'exec/ExecuteRegisterEvent.inc',
	'exec/ExecuteRegisterResult.inc',
	'exec/ExecuteRegisterDispatch.inc',
	'exec/interfaces/ExecuteInterfaceRegistry.php',
	'exec/ExecuteRegistry.inc',
	'polyfill/exec/Native.inc',
	'exec/Execute.inc',
] as $file) {
	require $ref . $file;
}

if (!\extension_loaded('raidkon_unified')) {
	\fwrite(STDERR, "exec-smoke-test: raidkon_unified extension required for ExecuteSpecCompiler\n");
	exit(1);
}
if (!\class_exists('raidkon\\unified\\exec\\ExecuteSpecCompiler', false)) {
	\fwrite(STDERR, "exec-smoke-test: ExecuteSpecCompiler C class missing\n");
	exit(1);
}

use raidkon\unified\exec\ExecuteSpecCompiler;
use raidkon\unified\exec\parser\CommandTree;
use raidkon\unified\exec\parser\ExecuteCombinate;
use raidkon\unified\exec\parser\ExecuteCommand;
use raidkon\unified\exec\parser\ExecuteOperator;
use raidkon\unified\exec\parser\ExecutePartType;
use raidkon\unified\exec\parser\ParseCommandRegistry;
use raidkon\unified\exec\parser\php\Command;
use raidkon\unified\exec\parser\php\ParserCommand;
use raidkon\unified\exec\parser\RunType;

$expected1 = new ExecuteCombinate('cmd1 | cmd2 && cmd3', [
	new ExecuteCombinate('cmd1 | cmd2', [new ExecuteCommand('cmd1'), new ExecuteOperator('|'), new ExecuteCommand('cmd2')]),
	new ExecuteOperator('&&'),
	new ExecuteCommand('cmd3'),
]);
$parsed1 = CommandTree::parse('cmd1 | cmd2 && cmd3');
\assert($parsed1 instanceof ExecuteCombinate);
\assert($parsed1->raw === $expected1->raw);
\assert(\count($parsed1->parts) === 3);
\assert($parsed1->parts[0] instanceof ExecuteCombinate);
\assert($parsed1->parts[0]->raw === 'cmd1 | cmd2');
\assert($parsed1->parts[1]->type === ExecutePartType::OPERATOR);
\assert($parsed1->parts[1]->raw === '&&');
\assert($parsed1->parts[2]->type === ExecutePartType::COMMAND);
\assert($parsed1->parts[2]->raw === 'cmd3');
\assert($parsed1->parts[2]->exec === 'cmd3');
\assert($parsed1->parts[2]->argv === ['cmd3']);
\assert($parsed1->build() === 'cmd1 | cmd2 && cmd3');

$phpCmd = CommandTree::parse('/usr/local/bin/php -d pcov.enabled=1 -d pcov.initial.files=64 script.php');
\assert($phpCmd instanceof ExecuteCommand);
\assert($phpCmd->exec === '/usr/local/bin/php');
\assert($phpCmd->argv === ['/usr/local/bin/php', '-d', 'pcov.enabled=1', '-d', 'pcov.initial.files=64', 'script.php']);
\assert($phpCmd->run_type === RunType::CMD);

$inline = CommandTree::parse("php -r 'echo 1;'");
\assert($inline instanceof ExecuteCommand);
\assert($inline->run_type === RunType::CMD);
\assert($inline->real_exec === 'php');

$shebangScript = \sys_get_temp_dir() . '/zetep-exec-shebang-test-' . \getmypid() . '.php';
\file_put_contents($shebangScript, "#!/usr/bin/env php\n<?php\n");
$viaShebang = CommandTree::parse($shebangScript);
\assert($viaShebang instanceof ExecuteCommand);
\assert($viaShebang->exec === $shebangScript);
\assert($viaShebang->real_exec === 'php');
\assert($viaShebang->run_type === RunType::SHEBANG);
@\unlink($shebangScript);

$missing = CommandTree::parse('/no/such/binary');
\assert($missing instanceof ExecuteCommand);
\assert($missing->real_exec === '/no/such/binary');

ParseCommandRegistry::register(...ParseCommandRegistry::defaultParsers());
$phpCmd = CommandTree::parse('/usr/local/bin/php -d pcov.enabled=1 -d pcov.initial.files=64 script.php');
$inline = CommandTree::parse("php -r 'echo 1;'");
$shebangScript2 = \sys_get_temp_dir() . '/zetep-exec-shebang-test2-' . \getmypid() . '.php';
\file_put_contents($shebangScript2, "#!/usr/bin/env php\n<?php\n");
$viaShebang = CommandTree::parse($shebangScript2);
@\unlink($shebangScript2);

$phpParser = new ParserCommand();
\assert($phpParser->isOwn($phpCmd));
\assert($phpParser->isOwn($inline));
\assert($phpParser->isOwn($viaShebang));
\assert($phpParser->isOwn(CommandTree::parse('php8.4 script.php')));
\assert(!$phpParser->isOwn(new ExecuteCommand('grep foo')));
\assert(!$phpParser->isOwn($missing));
$parsedPhp = $phpParser->parseCmd($phpCmd);
\assert($parsedPhp instanceof Command);
\assert($parsedPhp->raw === $phpCmd->raw);
\assert($parsedPhp->run_script === 'script.php');
\assert($parsedPhp->ini_sets === [
	'pcov.enabled' => '1',
	'pcov.initial.files' => '64',
]);
\assert($parsedPhp->any_argv === []);
\assert($parsedPhp->inline_code === null);

$parsedInline = $phpParser->parseCmd($inline);
\assert($parsedInline->inline_code === 'echo 1;');
\assert($parsedInline->run_script === null);
\assert($parsedInline->ini_sets === []);

$shebangWithArgs = \sys_get_temp_dir() . '/zetep-exec-shebang-args-' . \getmypid() . '.php';
\file_put_contents($shebangWithArgs, "#!/usr/bin/env php\n<?php\n");
$viaShebangArgs = $phpParser->parseCmd(CommandTree::parse($shebangWithArgs . ' -d pcov.enabled=1 extra'));
\assert($viaShebangArgs instanceof Command);
\assert($viaShebangArgs->run_script === $shebangWithArgs);
\assert($viaShebangArgs->ini_sets === ['pcov.enabled' => '1']);
\assert($viaShebangArgs->any_argv === ['extra']);
\assert($viaShebangArgs->run_type === RunType::SHEBANG);
@\unlink($shebangWithArgs);

\assert(\count(ParseCommandRegistry::defaultParsers()) === 1);
\assert(ParseCommandRegistry::defaultParsers()[0] instanceof ParserCommand);
ParseCommandRegistry::register($phpParser);
ParseCommandRegistry::unregister($phpParser);
ParseCommandRegistry::clearAll();

ParseCommandRegistry::register(...ParseCommandRegistry::defaultParsers());
$piped = CommandTree::parse('php -d x=1 script.php | ls');
\assert($piped instanceof ExecuteCombinate);
\assert($piped->parts[0] instanceof Command);
\assert($piped->parts[0]->run_script === 'script.php');
\assert($piped->parts[0]->ini_sets === ['x' => '1']);
\assert($piped->parts[2] instanceof ExecuteCommand);
\assert(!($piped->parts[2] instanceof Command));

$phpunit = CommandTree::parse('php -d memory_limit=128M vendor/bin/phpunit --no-coverage');
\assert($phpunit instanceof Command);
\assert($phpunit->run_script === 'vendor/bin/phpunit');
\assert($phpunit->ini_sets === ['memory_limit' => '128M']);
\assert($phpunit->any_argv === ['--no-coverage']);

$composer = CommandTree::parse("'/usr/local/bin/php' /usr/bin/composer create-project symfony/phpunit-bridge --prefer-dist -s dev");
\assert($composer instanceof Command);
\assert($composer->run_script === '/usr/bin/composer');
\assert($composer->flags === []);
\assert($composer->any_argv === ['create-project', 'symfony/phpunit-bridge', '--prefer-dist', '-s', 'dev']);
\assert($composer->build() === "'/usr/local/bin/php' /usr/bin/composer create-project symfony/phpunit-bridge --prefer-dist -s dev");
ParseCommandRegistry::clearAll();

\ini_set('exec.auto_registration_default_parser', '1');
ParseCommandRegistry::tryAutoRegisterDefaults();
$auto = CommandTree::parse('php -d x=1 script.php');
\assert($auto instanceof Command);
\assert($auto->run_script === 'script.php');
ParseCommandRegistry::clearAll();
\ini_set('exec.auto_registration_default_parser', '0');

$expected2 = new ExecuteCombinate('cmd1 && cmd2 | cmd3', [
	new ExecuteCommand('cmd1'),
	new ExecuteOperator('&&'),
	new ExecuteCombinate('cmd2 | cmd3', [new ExecuteCommand('cmd2'), new ExecuteOperator('|'), new ExecuteCommand('cmd3')]),
]);
$parsed2 = CommandTree::parse('cmd1 && cmd2 | cmd3');
\assert($parsed2 instanceof ExecuteCombinate);
\assert($parsed2->raw === $expected2->raw);
\assert($parsed2->parts[0]->raw === 'cmd1');
\assert($parsed2->parts[1]->raw === '&&');
\assert($parsed2->parts[2] instanceof ExecuteCombinate);
\assert($parsed2->parts[2]->raw === 'cmd2 | cmd3');
\assert($parsed2->build() === 'cmd1 && cmd2 | cmd3');

\assert($inline->build() === "php -r 'echo 1;'");
\assert($phpCmd->build() === '/usr/local/bin/php -d pcov.enabled=1 -d pcov.initial.files=64 script.php');

$specSimple = ExecuteSpecCompiler::fromString('/usr/local/bin/php -d x=1 script.php');
\assert($specSimple->argv !== null);
\assert($specSimple->argv[0] === '/usr/local/bin/php');
\assert(!$specSimple->isPipeline);
\assert(!$specSimple->isCompound);
\assert($specSimple->shell !== '');

$specPipe = ExecuteSpecCompiler::fromString('php a.php | grep x');
\assert($specPipe->isPipeline);
\assert($specPipe->argv === null);

$specArgv = ExecuteSpecCompiler::fromArgv(['/usr/bin/php', '-v']);
\assert($specArgv->argv === ['/usr/bin/php', '-v']);
\assert($specArgv->parsed instanceof ExecuteCommand);
\assert($specArgv->parsed->exec === '/usr/bin/php');

echo "exec-smoke-test: OK\n";
