<?php
declare(strict_types=1);

require_once \dirname(__DIR__, 3) . '/bootstrap_safe.inc';

/** Load phar provider from extension-dir (compile-to-/tmp safe). */
$dir = __DIR__;

foreach ([
	'Meta.inc' => 'raidkon\\unified\\fs\\provider\\phar\\Meta',
	'FileContentStream.inc' => 'raidkon\\unified\\fs\\provider\\phar\\FileContentStream',
	'PathInfo.inc' => 'raidkon\\unified\\fs\\provider\\phar\\PathInfo',
	'Fs.inc' => 'raidkon\\unified\\fs\\provider\\phar\\Fs',
] as $file => $fqcn) {
	raidkon_unified_bootstrap_load_once($fqcn, static function () use ($dir, $file): void {
		$path = $dir . '/' . $file;
		if (!\is_file($path)) {
			$path = __DIR__ . '/' . $file;
		}
		require_once $path;
	});
}
