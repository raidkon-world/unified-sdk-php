<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\polyfill\\async\\Promise');

function test(): void
{
	$p1 = new \raidkon\unified\polyfill\async\Promise(static function (callable $resolve, callable $reject): void {
		echo 'p1: 1', PHP_EOL;
		\raidkon\unified\polyfill\async\await(\raidkon\unified\async\sleep(150));
		echo 'p1: 1', PHP_EOL;
		$resolve(null);
	});
	$p2 = new \raidkon\unified\polyfill\async\Promise(static function (callable $resolve, callable $reject): void {
		echo 'p2: 2', PHP_EOL;
		\raidkon\unified\polyfill\async\await(\raidkon\unified\async\sleep(300));
		echo 'p2: 3', PHP_EOL;
		$resolve(null);
	});
	$p3 = new \raidkon\unified\polyfill\async\Promise(static function (callable $resolve, callable $reject): void {
		echo 'p3: 3', PHP_EOL;
		\raidkon\unified\polyfill\async\await(\raidkon\unified\async\sleep(250));
		echo 'p3: 2', PHP_EOL;
		$resolve(null);
	});

	echo 'test start', PHP_EOL;
	\raidkon\unified\polyfill\async\await(\raidkon\unified\polyfill\async\Promise::allSettled([$p1, $p2, $p3]));
	echo 'test finish', PHP_EOL;
}

echo 'start', PHP_EOL;
\raidkon\unified\polyfill\async\async(static function (): void {
	test();
});
echo 'finish', PHP_EOL;
