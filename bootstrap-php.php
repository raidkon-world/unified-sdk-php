<?php
declare(strict_types=1);

/**
 * PHP bootstrap для raidkon\unified API (userland / composer).
 *
 * Runtime: требуется ext-raidkon_unified (.so-only; reference/php-inc не загружается расширением).
 * Dev-only fallback: RAIDKON_UNIFIED_INC → каталог reference/php-inc (без собранного .so).
 */
(function (): void {
	if (raidkon_unified_runtime_ready()) {
		return;
	}

	if (\extension_loaded('raidkon_unified')) {
		throw new \RuntimeException(
			'raidkon\\unified: ext-raidkon_unified загружен, но async polyfill недоступен '
			. '(проверьте сборку расширения; legacy RINIT — RAIDKON_UNIFIED_INC_LEGACY=1)',
		);
	}

	if (raidkon_unified_is_stub_promise()) {
		throw new \RuntimeException(
			'raidkon\\unified: активен IDE-stub Promise (stubs/). '
			. 'Уберите PSR-4 autoload stubs из composer.json пакета unified-php-stubs.',
		);
	}

	$prefix = raidkon_unified_bootstrap_resolve_inc_prefix();
	if ($prefix === null) {
		throw new \RuntimeException(
			'raidkon\\unified polyfill не найден: установите ext-raidkon_unified '
			. 'или задайте RAIDKON_UNIFIED_INC с каталогом reference/php-inc '
			. '(dev-only; должен содержать polyfill/async/await.inc)',
		);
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

	if (!raidkon_unified_runtime_ready()) {
		throw new \RuntimeException('raidkon\\unified polyfill: bootstrap завершился, но Promise/await недоступны');
	}
})();

function raidkon_unified_runtime_ready(): bool
{
	if (!\function_exists('raidkon\unified\polyfill\async\await')) {
		return false;
	}

	if (!\class_exists(\raidkon\unified\polyfill\async\Promise::class, false)) {
		return false;
	}

	return !raidkon_unified_is_stub_promise();
}

function raidkon_unified_is_stub_promise(): bool
{
	if (!\class_exists(\raidkon\unified\polyfill\async\Promise::class, false)) {
		return false;
	}

	$method = new \ReflectionMethod(\raidkon\unified\polyfill\async\Promise::class, 'deferred');
	if ($method->isInternal()) {
		return false;
	}

	$file = $method->getFileName();
	if (!\is_string($file)) {
		return false;
	}

	return str_contains($file, '/stubs/') || str_contains($file, '\\stubs\\');
}

function raidkon_unified_bootstrap_resolve_inc_prefix(): ?string
{
	$candidates = [];

	$envInc = getenv('RAIDKON_UNIFIED_INC');
	if (is_string($envInc) && $envInc !== '') {
		$candidates[] = rtrim($envInc, '/\\') . '/';
	}

	$candidates[] = __DIR__ . '/reference/php-inc/';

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
