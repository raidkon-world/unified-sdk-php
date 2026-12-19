--TEST--
bootstrap-php.php: internal Promise::deferred is not treated as IDE stub
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
declare(strict_types=1);

$method = new ReflectionMethod(raidkon\unified\polyfill\async\Promise::class, 'deferred');
if (!$method->isInternal() || $method->getFileName() !== false) {
	echo "expected internal Promise::deferred\n";
	exit(1);
}

$bootstrap = getcwd() . '/bootstrap-php.php';
if (!is_file($bootstrap)) {
	echo "bootstrap-php.php not found in cwd\n";
	exit(1);
}
require $bootstrap;

if (!raidkon_unified_runtime_ready()) {
	echo "runtime not ready after bootstrap\n";
	exit(1);
}
if (raidkon_unified_is_stub_promise()) {
	echo "internal Promise must not be detected as stub\n";
	exit(1);
}

echo "ok\n";
?>
--EXPECT--
ok
