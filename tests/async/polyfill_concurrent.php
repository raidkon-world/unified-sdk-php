<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\polyfill\\async\\Promise');

$p1 = new \raidkon\unified\polyfill\async\Promise(static function (callable $resolve, callable $reject): void {
	\raidkon\unified\polyfill\async\await(\raidkon\unified\async\sleep(150));
	echo 1, PHP_EOL;
	$resolve(null);
});
$p2 = new \raidkon\unified\polyfill\async\Promise(static function (callable $resolve, callable $reject): void {
	\raidkon\unified\polyfill\async\await(\raidkon\unified\async\sleep(200));
	echo 2, PHP_EOL;
	$resolve(null);
});
$p3 = new \raidkon\unified\polyfill\async\Promise(static function (callable $resolve, callable $reject): void {
	\raidkon\unified\polyfill\async\await(\raidkon\unified\async\sleep(250));
	echo 3, PHP_EOL;
	$resolve(null);
});

\raidkon\unified\polyfill\async\await(
	\raidkon\unified\polyfill\async\Promise::allSettled([$p1, $p2, $p3]),
);
