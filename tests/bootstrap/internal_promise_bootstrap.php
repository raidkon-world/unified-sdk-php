<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\polyfill\\async\\Promise');

$method = new ReflectionMethod(raidkon\unified\polyfill\async\Promise::class, 'deferred');
if (!$method->isInternal()) {
	fwrite(STDERR, "Promise::deferred должен быть internal-методом расширения\n");
	exit(1);
}
if ($method->getFileName() !== false) {
	fwrite(STDERR, 'ReflectionMethod::getFileName() для internal Promise вернул ' . var_export($method->getFileName(), true) . PHP_EOL);
	exit(1);
}

require dirname(__DIR__, 2) . '/bootstrap-php.php';

if (!raidkon_unified_runtime_ready()) {
	fwrite(STDERR, "после bootstrap runtime должен быть готов\n");
	exit(1);
}
if (raidkon_unified_is_stub_promise()) {
	fwrite(STDERR, "internal Promise не должен считаться IDE-stub\n");
	exit(1);
}

echo "ok\n";
