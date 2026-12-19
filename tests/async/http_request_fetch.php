<?php
declare(strict_types=1);

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\http\\Request');

use raidkon\unified\http\InitOptions;
use raidkon\unified\http\Request;
use function raidkon\unified\http\fetch;
use function raidkon\unified\polyfill\async\await;

$request = new Request('https://example.com/', new InitOptions(
	method: 'GET',
	headers: ['X-Test' => '1'],
));

if ($request->url() !== 'https://example.com/') {
	fwrite(STDERR, 'Request::url() вернул неожиданное значение: ' . var_export($request->url(), true) . PHP_EOL);
	exit(1);
}
if ($request->method() !== 'GET') {
	fwrite(STDERR, 'Request::method() вернул неожиданное значение: ' . var_export($request->method(), true) . PHP_EOL);
	exit(1);
}
if (($request->headers()['X-Test'] ?? null) !== '1') {
	fwrite(STDERR, "Request::headers() не вернул заголовок X-Test\n");
	exit(1);
}
if (!$request->options() instanceof InitOptions) {
	fwrite(STDERR, "Request::options() должен вернуть InitOptions\n");
	exit(1);
}

$response = await(fetch('https://example.com/'));
if ($response->status() !== 200) {
	fwrite(STDERR, 'fetch status=' . $response->status() . PHP_EOL);
	exit(1);
}
if ($response->body() === '') {
	fwrite(STDERR, "fetch вернул пустое тело\n");
	exit(1);
}
$bodyBefore = $response->body();
for ($i = 0; $i < 50; $i++) {
	$junk[] = str_repeat('Z', 800);
}
if ($response->body() !== $bodyBefore || !str_contains($response->body(), 'Example Domain')) {
	fwrite(STDERR, "fetch body повреждён после освобождения внутренних буферов\n");
	exit(1);
}

$signal = new raidkon\unified\http\AbortSignal();
if ($signal->isAborted()) {
	fwrite(STDERR, "новый AbortSignal не должен быть aborted\n");
	exit(1);
}

$emptyOptions = new InitOptions(method: 'GET', headers: []);
if ($emptyOptions->headers !== []) {
	fwrite(STDERR, "InitOptions с headers=[] должен сохранить пустой массив\n");
	exit(1);
}

$emptyResponse = new raidkon\unified\http\Response(204, [], '');
if ($emptyResponse->status() !== 204 || $emptyResponse->headers() !== [] || $emptyResponse->body() !== '') {
	fwrite(STDERR, "Response с пустыми headers=[] собрался неверно\n");
	exit(1);
}

$emptyHeaderResponse = await(fetch('https://example.com/', new InitOptions(
	method: 'GET',
	headers: [],
)));
if ($emptyHeaderResponse->status() !== 200) {
	fwrite(STDERR, 'fetch с пустыми headers status=' . $emptyHeaderResponse->status() . PHP_EOL);
	exit(1);
}

$abandoned = fetch('https://example.com/');
if (!$abandoned instanceof raidkon\unified\polyfill\async\Promise) {
	fwrite(STDERR, "fetch без await должен вернуть Promise\n");
	exit(1);
}

$router = sys_get_temp_dir() . '/raidkon-unified-http-echo.php';
file_put_contents(
	$router,
	'<?php header("Content-Type: text/plain"); echo $_SERVER["REQUEST_METHOD"], "\n", file_get_contents("php://input");',
);
$server = proc_open(
	['php', '-n', '-S', '127.0.0.1:18081', $router],
	[1 => ['file', '/dev/null', 'w'], 2 => ['file', '/dev/null', 'w']],
	$pipes,
);
if (!is_resource($server)) {
	fwrite(STDERR, "не удалось запустить локальный HTTP-сервер\n");
	exit(1);
}

$ready = false;
for ($i = 0; $i < 50; $i++) {
	$fp = @fsockopen('127.0.0.1', 18081);
	if (is_resource($fp)) {
		fclose($fp);
		$ready = true;
		break;
	}
	usleep(20000);
}
if (!$ready) {
	proc_terminate($server);
	proc_close($server);
	fwrite(STDERR, "локальный HTTP-сервер не открыл порт 18081\n");
	exit(1);
}

try {
	$post = await(fetch('http://127.0.0.1:18081/', new InitOptions(
		method: 'POST',
		headers: ['Content-Type' => 'text/plain'],
		body: 'hello-body',
	)));
	if ($post->status() !== 200 || $post->body() !== "POST\nhello-body") {
		fwrite(STDERR, 'POST body не дошёл до сервера: ' . var_export($post->body(), true) . PHP_EOL);
		exit(1);
	}

	$propfind = await(fetch('http://127.0.0.1:18081/', new InitOptions(
		method: 'PROPFIND',
		headers: ['Depth' => '0', 'Content-Type' => 'application/xml; charset=utf-8'],
		body: '<d:propfind/>',
	)));
	if ($propfind->status() !== 200 || $propfind->body() !== "PROPFIND\n<d:propfind/>") {
		fwrite(STDERR, 'PROPFIND body не дошёл до сервера: ' . var_export($propfind->body(), true) . PHP_EOL);
		exit(1);
	}
} finally {
	proc_terminate($server);
	proc_close($server);
	@unlink($router);
}

echo "ok\n";
