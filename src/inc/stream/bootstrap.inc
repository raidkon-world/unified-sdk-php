<?php
declare(strict_types=1);

/** Load stream layer from extension-dir (not __DIR__ alone — compile-to-/tmp safe). */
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

$loadOnce = static function (string $fqcn, callable $loader) use ($load, $loadPolyfill): void {
	if (\enum_exists($fqcn, false) || \interface_exists($fqcn, false) || \class_exists($fqcn, false)) {
		return;
	}
	$loader();
};

$loadOnce('raidkon\unified\polyfill\stream\enums\StreamType', static fn () => $loadPolyfill('enums/StreamType.inc'));
$loadOnce('raidkon\unified\stream\enums\LockOperation', static fn () => $load('enums/LockOperation.inc'));
$loadOnce('raidkon\unified\stream\enums\CryptoMethod', static fn () => $load('enums/CryptoMethod.inc'));

foreach ([
	'raidkon\unified\stream\interfaces\StreamInterface' => static fn () => $load('interfaces/StreamInterface.inc'),
	'raidkon\unified\stream\interfaces\CryptoMetaInterface' => static fn () => $load('interfaces/CryptoMetaInterface.inc'),
	'raidkon\unified\stream\interfaces\SocketStreamInterface' => static fn () => $load('interfaces/SocketStreamInterface.inc'),
] as $fqcn => $loader) {
	$loadOnce($fqcn, $loader);
}

foreach ([
	'raidkon\unified\polyfill\stream\interfaces\BaseStreamInterface' => static fn () => $loadPolyfill('interfaces/BaseStreamInterface.inc'),
	'raidkon\unified\polyfill\stream\interfaces\StreamInterface' => static fn () => $loadPolyfill('interfaces/StreamInterface.inc'),
	'raidkon\unified\polyfill\stream\interfaces\DirectoryStreamInterface' => static fn () => $loadPolyfill('interfaces/DirectoryStreamInterface.inc'),
] as $fqcn => $loader) {
	$loadOnce($fqcn, $loader);
}
