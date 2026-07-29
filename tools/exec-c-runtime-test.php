<?php
declare(strict_types=1);

if (!\function_exists('raidkon_unified_exec_native')) {
	fwrite(STDERR, "raidkon_unified extension not loaded\n");
	exit(1);
}

$lines = [];
$code = 0;
\var_dump(\raidkon_unified_exec_native('exec', ['echo native-bridge-ok', &$lines, &$code]));
\var_dump($lines, $code);

$response = \raidkon\unified\exec\Execute::run(
	'echo execute-layer-ok',
	new \raidkon\unified\exec\Option(captureStdout: true),
);
\var_dump($response->getStdout(), $response->getExitCode());

echo "exec-c-runtime-test: OK\n";
