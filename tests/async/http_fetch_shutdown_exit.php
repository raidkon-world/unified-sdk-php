<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\http\\Response');

use function raidkon\unified\polyfill\async\await;
use function raidkon\unified\http\fetch;

$response = await(fetch('https://www.example.com/'));
if ($response->status() !== 200) {
	fwrite(STDERR, 'unexpected status: ' . $response->status() . PHP_EOL);
	exit(1);
}

$empty = new raidkon\unified\http\Response(200, [], 'ok');
if ($empty->body() !== 'ok' || $empty->headers() !== []) {
	fwrite(STDERR, "Response([],) не должен падать на interned empty array\n");
	exit(1);
}

echo "ok\n";
