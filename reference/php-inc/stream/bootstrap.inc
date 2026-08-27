<?php
declare(strict_types=1);

require_once \dirname(__DIR__) . '/bootstrap_safe.inc';

/** Load stream layer from extension_dir (canonical path for RINIT + userland require_once). */
$extDir = \rtrim((string) \ini_get('extension_dir'), '/') . '/stream';
$dir = \is_dir($extDir) ? $extDir : __DIR__;

$polyfillDir = \rtrim((string) \ini_get('extension_dir'), '/') . '/polyfill/stream';
$polyfillFallback = \dirname(__DIR__) . '/polyfill/stream';

$load = static function (string $relative) use ($dir): void {
	$path = $dir . '/' . $relative;
	if (!\is_file($path)) {
		$path = __DIR__ . '/' . $relative;
	}
	require_once $path;
};

$loadPolyfill = static function (string $relative) use ($polyfillDir, $polyfillFallback): void {
	$path = $polyfillDir . '/' . $relative;
	if (!\is_file($path)) {
		$path = $polyfillFallback . '/' . $relative;
	}
	require_once $path;
};

raidkon_unified_bootstrap_load_once(
	'raidkon\unified\polyfill\stream\enums\StreamType',
	static fn () => $loadPolyfill('enums/StreamType.inc')
);
raidkon_unified_bootstrap_load_once(
	'raidkon\unified\stream\enums\LockOperation',
	static fn () => $load('enums/LockOperation.inc')
);
raidkon_unified_bootstrap_load_once(
	'raidkon\unified\stream\enums\CryptoMethod',
	static fn () => $load('enums/CryptoMethod.inc')
);

foreach ([
	'raidkon\unified\stream\interfaces\StreamInterface' => static fn () => $load('interfaces/StreamInterface.inc'),
	'raidkon\unified\stream\interfaces\CryptoMetaInterface' => static fn () => $load('interfaces/CryptoMetaInterface.inc'),
	'raidkon\unified\stream\interfaces\SocketStreamInterface' => static fn () => $load('interfaces/SocketStreamInterface.inc'),
] as $fqcn => $loader) {
	raidkon_unified_bootstrap_load_once($fqcn, $loader);
}

foreach ([
	'raidkon\unified\polyfill\stream\interfaces\BaseStreamInterface' => static fn () => $loadPolyfill('interfaces/BaseStreamInterface.inc'),
	'raidkon\unified\polyfill\stream\interfaces\StreamInterface' => static fn () => $loadPolyfill('interfaces/StreamInterface.inc'),
	'raidkon\unified\polyfill\stream\interfaces\DirectoryStreamInterface' => static fn () => $loadPolyfill('interfaces/DirectoryStreamInterface.inc'),
] as $fqcn => $loader) {
	raidkon_unified_bootstrap_load_once($fqcn, $loader);
}
