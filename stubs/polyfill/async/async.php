<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\async;

/**
 * Запуск callable в fiber: sync-часть выполняется сразу, на первом await управление
 * возвращается вызывающему коду (аналог JS async function без await у caller).
 */
function async(callable $fn): void
 {}

/**
 * Дождаться завершения всех pending fiber и таймеров event loop.
 */
function run(): void
 {}

if (!\defined('RAIDKON_UNIFIED_ASYNC_SHUTDOWN_REGISTERED')) {
	\define('RAIDKON_UNIFIED_ASYNC_SHUTDOWN_REGISTERED', true);
	if (\php_sapi_name() !== 'embed') {
		\register_shutdown_function(static function (): void  {});
	}
}
