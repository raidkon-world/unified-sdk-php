<?php
declare(strict_types=1);

require __DIR__ . '/bootstrap.php';
require __DIR__ . '/TestSupport.php';

$ufsrFsSource = (new \ReflectionClass(\raidkon\unified\fs\provider\ufsr\UfsrFs::class))->getFileName();
$usingExtensionUfsr = $ufsrFsSource !== false
	&& !\str_ends_with((string) $ufsrFsSource, '/UfsrFs.inc');
if ($usingExtensionUfsr) {
	\fwrite(STDERR, "UFSR suite: C extension UfsrFs (inc-free)\n");
}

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
