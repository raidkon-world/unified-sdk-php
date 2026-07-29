<?php
declare(strict_types=1);

require __DIR__ . '/bootstrap.php';
require __DIR__ . '/TestSupport.php';

use UfsrTest\Runner;

$runner = new Runner();

foreach ([
	__DIR__ . '/FormatUnitTest.php',
	__DIR__ . '/V2IntegrationTest.php',
	__DIR__ . '/UfsrFsTest.php',
	__DIR__ . '/ComprehensiveTest.php',
] as $suiteFile) {
	$register = require $suiteFile;
	$register($runner);
}

if ((string) (getenv('UFSR_TEST_100K') ?: '') === '1') {
	$register = require __DIR__ . '/LargeInitTest.php';
	$register($runner);
}

exit($runner->exitCode());
