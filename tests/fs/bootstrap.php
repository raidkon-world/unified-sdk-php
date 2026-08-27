<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\fs\\interfaces\\FsInterface');

if (!\function_exists('raidkon\unified\fs\handler\path\absolute')) {
	require_once __DIR__ . '/../ufsr/HandlerPolyfill.inc';
}
