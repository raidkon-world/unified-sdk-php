<?php
declare(strict_types=1);

/**
 * Регресс: fetch() с динамической (не интернированной) строкой URL.
 *
 * В 0.1.3 `raidkon_http_request_from_url()` клал url в zval через ZVAL_STR()
 * без addref, а затем делал zval_ptr_dtor(&url_zv). Для литерала из opcache
 * это было незаметно (интернированные строки release игнорируют), но для
 * строки, собранной конкатенацией, dtor уменьшал чужой refcount: строка
 * освобождалась, пока Request продолжал на неё ссылаться, и следующий
 * запрос/аллокация падали с `zend_mm_heap corrupted` (SIGABRT).
 *
 * Проверяем оба пути: литерал (интернированный) и конкатенацию (обычная
 * строка), по два fetch на каждый, затем освобождаем Response и нагружаем
 * кучу — так stale-dtor гарантированно успевает сработать.
 */

require_once __DIR__ . '/../require_extension.php';

raidkon_unified_tests_require_extension('raidkon\\unified\\http\\Request');

use raidkon\unified\http\InitOptions;
use function raidkon\unified\http\fetch;
use function raidkon\unified\polyfill\async\await;

$host = 'https://example.com';
$path = '/';

$urls = [
	'literal' => 'https://example.com/',
	'dynamic' => $host . $path,
];

foreach ($urls as $kind => $url) {
	for ($i = 1; $i <= 2; $i++) {
		$response = await(fetch($url, new InitOptions(method: 'GET', headers: [])));
		if ($response->status() !== 200) {
			fwrite(STDERR, "{$kind} #{$i}: fetch status=" . $response->status() . PHP_EOL);
			exit(1);
		}
		if (!str_contains($response->body(), 'Example Domain')) {
			fwrite(STDERR, "{$kind} #{$i}: тело ответа повреждено" . PHP_EOL);
			exit(1);
		}
		unset($response);
	}
}

// Нагрузка на кучу: при повреждённом refcount падение случается здесь.
$junk = [];
for ($i = 0; $i < 200; $i++) {
	$junk[] = str_repeat('Z', 800);
}
if (count($junk) !== 200) {
	fwrite(STDERR, "куча повреждена: массив не собрался" . PHP_EOL);
	exit(1);
}
unset($junk);

// Повторный fetch после освобождения — тот же путь, но с уже освобождённым
// Request внутри предыдущего вызова.
$again = await(fetch($urls['dynamic'], new InitOptions(method: 'GET', headers: [])));
if ($again->status() !== 200) {
	fwrite(STDERR, 'повторный fetch status=' . $again->status() . PHP_EOL);
	exit(1);
}

echo "ok\n";
