<?php
declare(strict_types=1);

/**
 * PHP bootstrap для raidkon\unified API, когда ext не загрузил inc (или загружен частично).
 * Подключается через composer autoload files.
 */
(function (): void {
	if (\function_exists('raidkon\unified\polyfill\async\await')) {
		return;
	}

	// ext RINIT компилирует inc через /tmp/raidkon_unified_boot_*.php; require того же
	// файла из extension_dir даёт «Cannot redeclare class».
	if (\extension_loaded('raidkon_unified')) {
		return;
	}

	if (\class_exists('raidkon\unified\async\exceptions\AsyncException', false)) {
		return;
	}

	if (
		\enum_exists('raidkon\unified\stream\enums\LockOperation', false)
		|| \enum_exists('raidkon\unified\polyfill\stream\enums\StreamType', false)
	) {
		return;
	}

	$prefix = raidkon_unified_bootstrap_resolve_inc_prefix();
	if ($prefix === null) {
		return;
	}

	raidkon_unified_bootstrap_load_modules($prefix, [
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
	]);

	if (!\function_exists('raidkon\unified\http\fetch')) {
		raidkon_unified_bootstrap_load_modules($prefix, [
			'http/AbortSignal.php',
			'http/InitOptions.php',
			'http/Request.php',
			'http/Response.php',
			'polyfill/http/Transport.inc',
			'http/fetch.inc',
		]);
	}
})();

function raidkon_unified_bootstrap_resolve_inc_prefix(): ?string
{
	$candidates = [];

	$envInc = getenv('RAIDKON_UNIFIED_INC');
	if (is_string($envInc) && $envInc !== '') {
		$candidates[] = rtrim($envInc, '/\\') . '/';
	}

	$extDir = ini_get('extension_dir');
	if (is_string($extDir) && $extDir !== '' && !\extension_loaded('raidkon_unified')) {
		$candidates[] = rtrim($extDir, '/\\') . '/';
	}

	$candidates[] = __DIR__ . '/src/inc/';

	foreach ($candidates as $prefix) {
		if (is_file($prefix . 'polyfill/async/await.inc')) {
			return $prefix;
		}
	}

	return null;
}

/**
 * @param list<string> $modules
 */
function raidkon_unified_bootstrap_load_modules(string $prefix, array $modules): void
{
	foreach ($modules as $rel) {
		$path = $prefix . $rel;
		if (is_file($path)) {
			require_once $path;
		}
	}
}
