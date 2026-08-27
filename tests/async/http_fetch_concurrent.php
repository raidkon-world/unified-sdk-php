<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\http\\Response');

use raidkon\unified\polyfill\async\Promise;

$data = [
	'https://www.example.com/?n=1',
	'https://www.example.com/?n=2',
	'https://www.example.com/?n=3',
];

/** @return Promise<\raidkon\unified\http\Response> */
function test_fetch(string $url): Promise
{
	return new Promise(static function (callable $resolve, callable $reject) use ($url): void {
		$promise = \raidkon\unified\http\fetch($url);
		$result = \raidkon\unified\polyfill\async\await($promise);
		echo $url, ' => status=', $result->status(), PHP_EOL;
		$resolve($result);
	});
}

$waits = [];
foreach ($data as $url) {
	$waits[] = test_fetch($url);
}

$settled = \raidkon\unified\polyfill\async\await(
	Promise::allSettled($waits),
);

$ok = 0;
foreach ($settled as $item) {
	if ($item->status === 'fulfilled' && $item->value->status() === 200) {
		++$ok;
	}
}

if ($ok !== \count($data)) {
	fwrite(STDERR, 'got ' . $ok . '/' . \count($data) . " successful responses\n");
	exit(1);
}

echo "all {$ok} fetches ok\n";
