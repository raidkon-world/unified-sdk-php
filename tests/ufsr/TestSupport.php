<?php
declare(strict_types=1);

namespace UfsrTest;

use raidkon\unified\fs\RegistryFiles;
use raidkon\unified\fs\provider\ufsr\UfsrFs;

final class Assert
{
	public static function true(bool $condition, string $message = ''): void
	{
		if (!$condition) {
			throw new \RuntimeException($message !== '' ? $message : 'assert true failed');
		}
	}

	public static function same(mixed $expected, mixed $actual, string $message = ''): void
	{
		if ($expected !== $actual) {
			throw new \RuntimeException($message !== '' ? $message : 'assert same failed: ' . \var_export($actual, true));
		}
	}

	public static function null(mixed $value, string $message = ''): void
	{
		if ($value !== null) {
			throw new \RuntimeException($message !== '' ? $message : 'assert null failed');
		}
	}

	public static function notNull(mixed $value, string $message = ''): void
	{
		if ($value === null) {
			throw new \RuntimeException($message !== '' ? $message : 'assert not null failed');
		}
	}

	public static function throws(callable $fn, string $exceptionClass): void
	{
		try {
			$fn();
		} catch (\Throwable $e) {
			if (!$e instanceof $exceptionClass) {
				throw new \RuntimeException('expected ' . $exceptionClass . ', got ' . $e::class);
			}

			return;
		}
		throw new \RuntimeException('expected exception ' . $exceptionClass);
	}
}

/** @phpstan-type FsCtx array{dir:string,base:string,fs:UfsrFs,root:string} */
final class Harness
{
	/** @return FsCtx */
	public static function fresh(bool $allowWrite = true): array
	{
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: $allowWrite);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$fs->initRegistryFiles($registry);

		return ['dir' => $dir, 'base' => $base, 'fs' => $fs, 'root' => $fs->getRootDir()];
	}

	/** @param FsCtx $ctx */
	public static function p(array $ctx, string $rel): string
	{
		if ($rel === '' || $rel === '/') {
			return $ctx['root'];
		}

		return $ctx['root'] . '/' . \ltrim($rel, '/');
	}

	/** @param FsCtx $ctx */
	public static function reopen(array $ctx, bool $allowWrite = true): UfsrFs
	{
		return UfsrFs::fromFile($ctx['base'], allowWrite: $allowWrite);
	}

	public static function payload(int $size, int $seed = 0): string
	{
		if ($size === 0) {
			return '';
		}
		$chunk = \str_repeat(\chr(65 + ($seed % 26)), 256);

		return \substr(\str_repeat($chunk, (int) \ceil($size / 256)), 0, $size);
	}
}

final class Runner
{
	/** @var list<string> */
	private array $failures = [];
	private int $passed = 0;

	public function run(string $name, callable $fn): void
	{
		try {
			$fn();
			$this->passed++;
			echo "OK  {$name}\n";
		} catch (\Throwable $e) {
			$this->failures[] = "{$name}: {$e->getMessage()}";
			echo "FAIL {$name}: {$e->getMessage()}\n";
		}
	}

	/**
	 * @template T
	 * @param array<string|int, T> $cases
	 * @param callable(T, string|int): void $fn
	 */
	public function runCases(string $group, array $cases, callable $fn): void
	{
		$groupPassed = 0;
		/** @var list<string> */
		$groupFailures = [];
		foreach ($cases as $name => $case) {
			$label = $group . '/' . $name;
			try {
				$fn($case, $name);
				$groupPassed++;
				$this->passed++;
			} catch (\Throwable $e) {
				$msg = "{$label}: {$e->getMessage()}";
				$groupFailures[] = $msg;
				$this->failures[] = $msg;
			}
		}
		$total = $groupPassed + \count($groupFailures);
		if ($groupFailures === []) {
			echo "OK  {$group} ({$groupPassed}/{$total} cases)\n";
		} else {
			echo "FAIL {$group} ({$groupPassed}/{$total} passed)\n";
			foreach ($groupFailures as $failure) {
				echo "  - {$failure}\n";
			}
		}
	}

	public function exitCode(): int
	{
		echo "\nPassed: {$this->passed}, Failed: " . \count($this->failures) . "\n";
		foreach ($this->failures as $failure) {
			echo " - {$failure}\n";
		}

		return $this->failures === [] ? 0 : 1;
	}
}

function tempUfsrDir(): string
{
	$dir = \sys_get_temp_dir() . '/ufsr-test-' . \bin2hex(\random_bytes(4));
	\mkdir($dir, 0777, true);

	return $dir;
}
