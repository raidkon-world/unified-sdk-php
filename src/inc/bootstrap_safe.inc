<?php
declare(strict_types=1);

/**
 * Idempotent helpers for userland bootstrap.inc loaders.
 * Safe when ext RINIT already compiled the same symbols via /tmp/raidkon_unified_boot_*.php.
 */
if (!\function_exists('raidkon_unified_bootstrap_symbol_exists')) {
	function raidkon_unified_bootstrap_symbol_exists(string $fqcn): bool
	{
		return \enum_exists($fqcn, false)
			|| \interface_exists($fqcn, false)
			|| \class_exists($fqcn, false);
	}
}

if (!\function_exists('raidkon_unified_bootstrap_load_once')) {
	/**
	 * @param callable(): void $loader
	 */
	function raidkon_unified_bootstrap_load_once(string $fqcn, callable $loader): void
	{
		if (raidkon_unified_bootstrap_symbol_exists($fqcn)) {
			return;
		}
		$loader();
	}
}
