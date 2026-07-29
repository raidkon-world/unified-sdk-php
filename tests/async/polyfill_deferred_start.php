<?php
declare(strict_types=1);

$inc = \dirname(__DIR__, 2) . '/src/inc/';
$modules = [
	'async/exceptions/AsyncException.php',
	'async/exceptions/TimeoutException.php',
	'async/exceptions/CallCancelledException.php',
	'async/interfaces/PromiseInterface.inc',
	'async/interfaces/CallPromiseInterface.inc',
	'async/PromiseSettledResult.inc',
	'polyfill/async/EventLoop.inc',
	'polyfill/async/Promise.inc',
	'polyfill/async/await.inc',
	'polyfill/async/async.inc',
	'async/sleep.inc',
	'async/timeout.inc',
];

foreach ($modules as $module) {
	require $inc . $module;
}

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
