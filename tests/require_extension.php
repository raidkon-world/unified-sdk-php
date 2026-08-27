<?php
declare(strict_types=1);

/**
 * Load ext-raidkon_unified for tests/tools (.so-only, no reference/php-inc at runtime).
 *
 * @param non-empty-string|null $symbol Optional FQCN/interface/enum to verify after load.
 */
function raidkon_unified_tests_require_extension(?string $symbol = null): void
{
	if (!\extension_loaded('raidkon_unified')) {
		$so = \dirname(__DIR__) . '/.build/dist/raidkon_unified.so';
		if (!\is_file($so)) {
			throw new \RuntimeException(
				'ext-raidkon_unified not loaded and ' . $so . ' missing; run ./scripts/build.sh',
			);
		}

		throw new \RuntimeException(
			'ext-raidkon_unified not loaded; run: php -d extension=' . $so . ' '
			. ($_SERVER['argv'][0] ?? 'script.php'),
		);
	}

	if ($symbol === null || $symbol === '') {
		return;
	}

	$exists = \class_exists($symbol, false)
		|| \interface_exists($symbol, false)
		|| \enum_exists($symbol, false);

	if (!$exists) {
		throw new \RuntimeException("ext-raidkon_unified loaded but missing symbol: {$symbol}");
	}
}
