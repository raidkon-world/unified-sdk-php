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

if (!\enum_exists('raidkon\unified\polyfill\stream\enums\StreamType', false)) {
	$loadPolyfill('enums/StreamType.inc');
}
if (!\enum_exists('raidkon\unified\stream\enums\LockOperation', false)) {
	$load('enums/LockOperation.inc');
}
if (!\enum_exists('raidkon\unified\stream\enums\CryptoMethod', false)) {
	$load('enums/CryptoMethod.inc');
}
foreach ([
	'interfaces/StreamInterface.inc',
	'interfaces/CryptoMetaInterface.inc',
	'interfaces/SocketStreamInterface.inc',
] as $file) {
	$load($file);
}

foreach ([
	'interfaces/BaseStreamInterface.inc',
	'interfaces/StreamInterface.inc',
	'interfaces/DirectoryStreamInterface.inc',
] as $file) {
	$loadPolyfill($file);
}
