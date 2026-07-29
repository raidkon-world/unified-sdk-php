<?php
declare(strict_types=1);

require __DIR__ . '/bootstrap.php';
require \dirname(__DIR__) . '/ufsr/TestSupport.php';

use UfsrTest\Runner;

$runner = new Runner();

$register = require __DIR__ . '/GlobRegexUnitTest.php';
$register($runner);

exit($runner->exitCode());
