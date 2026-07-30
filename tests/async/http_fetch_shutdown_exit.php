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
	'polyfill/async/async.inc',
	'async/sleep.inc',
	'async/timeout.inc',
	'async/functions.inc',
	'http/AbortSignal.php',
	'http/InitOptions.php',
	'http/Request.php',
	'http/Response.php',
	'polyfill/http/Transport.inc',
	'http/fetch.inc',
];

foreach ($modules as $module) {
	require $inc . $module;
}

use function raidkon\unified\async\await;
use function raidkon\unified\http\fetch;

$response = await(fetch('https://www.example.com/'));
if ($response->status() !== 200) {
	fwrite(STDERR, 'unexpected status: ' . $response->status() . PHP_EOL);
	exit(1);
}

echo "ok\n";
