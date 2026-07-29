<?php
declare(strict_types=1);

/** Load phar provider from extension-dir (compile-to-/tmp safe). */
$dir = __DIR__;

foreach ([
	'Meta.inc',
	'FileContentStream.inc',
	'PathInfo.inc',
	'Fs.inc',
] as $file) {
	$path = $dir . '/' . $file;
	if (!\is_file($path)) {
		$path = __DIR__ . '/' . $file;
	}
	require_once $path;
}
