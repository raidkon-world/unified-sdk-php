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
	'polyfill/async/CallPromise.inc',
	'polyfill/async/await.inc',
	'async/sleep.inc',
	'async/timeout.inc',
	'async/functions.inc',
];

foreach ($modules as $module) {
	require $inc . $module;
}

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
