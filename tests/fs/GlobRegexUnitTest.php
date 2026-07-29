<?php
declare(strict_types=1);

use UfsrTest\Assert;
use UfsrTest\Runner;
use raidkon\unified\fs\Finder;
use raidkon\unified\fs\FinderOption;
use raidkon\unified\polyfill\fs\InvokeMeta;

return static function (Runner $r): void {
	$r->run('globMetaRegex detects star in common patterns', static function (): void {
		foreach ([false, true] as $expandBraces) {
			$regex = finderGlobMetaRegex($expandBraces);
			foreach (['fixtures/**/*.txt', '*.txt'] as $pattern) {
				Assert::true(
					\preg_match($regex, $pattern, $match, PREG_OFFSET_CAPTURE) === 1,
					"expected meta in {$pattern} with expandBraces=" . ($expandBraces ? 'true' : 'false'),
				);
				Assert::same('*', $match[0][0]);
			}
		}
	});

	$r->run('globMetaRegex ignores brace meta unless expandBraces', static function (): void {
		$pattern = 'dir/{a,b}.txt';
		Assert::true(\preg_match(finderGlobMetaRegex(false), $pattern) === 0);
		Assert::true(\preg_match(finderGlobMetaRegex(true), $pattern, $match, PREG_OFFSET_CAPTURE) === 1);
		Assert::same('{', $match[0][0]);
	});

	$r->run('globMetaRegex rejects broken double-bracket pattern', static function (): void {
		foreach (['fixtures/**/*.txt', '*.txt'] as $pattern) {
			Assert::true(\preg_match('#[[*?\[]]#', $pattern) === 0, 'broken pattern must not match ' . $pattern);
		}
	});

	$r->runCases('extractPatternDirPart', [
		'recursive' => ['pattern' => 'fixtures/**/*.txt', 'expandBraces' => false, 'expected' => 'fixtures'],
		'wildcard-only' => ['pattern' => '*.txt', 'expandBraces' => false, 'expected' => ''],
		'brace' => ['pattern' => 'vendor/{a,b}.txt', 'expandBraces' => true, 'expected' => 'vendor'],
	], static function (array $case): void {
		Assert::same(
			$case['expected'],
			finderExtractPatternDirPart($case['pattern'], $case['expandBraces']),
		);
	});

	$r->runCases('invoke globPatternDirPart', [
		'recursive' => ['pattern' => 'fixtures/**/*.txt', 'flags' => 0, 'expected' => 'fixtures'],
		'wildcard-only' => ['pattern' => '*.txt', 'flags' => 0, 'expected' => ''],
		'brace' => [
			'pattern' => 'vendor/{a,b}.txt',
			'flags' => \defined('GLOB_BRACE') ? \GLOB_BRACE : 0,
			'expected' => 'vendor',
		],
	], static function (array $case): void {
		if ($case['flags'] !== 0 && !\defined('GLOB_BRACE')) {
			return;
		}
		Assert::same($case['expected'], invokeGlobPatternDirPart($case['pattern'], $case['flags']));
	});
};

function finderGlobMetaRegex(bool $expandBraces): string
{
	$finder = Finder::create()->setOptions(new FinderOption(expandBraces: $expandBraces));
	$method = new \ReflectionMethod(Finder::class, 'globMetaRegex');
	$method->setAccessible(true);

	return (string) $method->invoke($finder);
}

function finderExtractPatternDirPart(string $pattern, bool $expandBraces): string
{
	$finder = Finder::create()->setOptions(new FinderOption(expandBraces: $expandBraces));
	$method = new \ReflectionMethod(Finder::class, 'extractPatternDirPart');
	$method->setAccessible(true);

	return (string) $method->invoke($finder, $pattern);
}

function invokeGlobPatternDirPart(string $pattern, int $flags): string
{
	$method = new \ReflectionMethod(InvokeMeta::class, 'globPatternDirPart');
	$method->setAccessible(true);

	return (string) $method->invoke(null, $pattern, $flags);
}
