<?php
declare(strict_types=1);

/**
 * Generate IDE stubs from reference/php-inc/ into stubs/.
 *
 * Usage: php scripts/generate-stubs.php
 */

$root = \dirname(__DIR__);
$srcInc = $root . '/reference/php-inc';
$stubsDir = $root . '/stubs';

/** @var list<string> */
$includePaths = [
	'async',
	'exceptions',
	'http',
	'exec',
	'fs/interfaces',
	'fs/iterators',
	'fs/pack',
	'polyfill/async',
	'polyfill/http',
	'polyfill/fs',
	'polyfill/exec',
];

/** @var list<string> */
$includeFiles = [
	'fs/AliasRegistry.inc',
	'fs/DirOption.php',
	'fs/EntitiesOption.php',
	'fs/Entity.inc',
	'fs/EntityInfo.inc',
	'fs/Finder.inc',
	'fs/FinderOption.php',
	'fs/FsRegistry.inc',
	'fs/Path.inc',
	'fs/ReadOption.php',
	'fs/RegistryEntry.inc',
	'fs/RegistryFiles.inc',
	'fs/RegistryFilesInit.inc',
	'fs/StatInfo.php',
	'fs/WriteOption.php',
];

if (!\is_dir($srcInc)) {
	fwrite(STDERR, "reference/php-inc not found: {$srcInc}\n");
	exit(1);
}

if (\is_dir($stubsDir)) {
	removeTree($stubsDir, ['README.md']);
}
\mkdir($stubsDir, 0755, true);

$written = 0;

foreach ($includePaths as $relPath) {
	$abs = $srcInc . '/' . $relPath;
	if (!\is_dir($abs)) {
		fwrite(STDERR, "skip missing dir: {$relPath}\n");
		continue;
	}
	$iterator = new RecursiveIteratorIterator(
		new RecursiveDirectoryIterator($abs, FilesystemIterator::SKIP_DOTS),
	);
	foreach ($iterator as $fileInfo) {
		if (!$fileInfo->isFile()) {
			continue;
		}
		$ext = $fileInfo->getExtension();
		if ($ext !== 'php' && $ext !== 'inc') {
			continue;
		}
		$rel = $relPath . '/' . $iterator->getSubPathname();
		writeStub($srcInc, $stubsDir, $rel, $ext);
		++$written;
	}
}

foreach ($includeFiles as $rel) {
	$ext = \pathinfo($rel, PATHINFO_EXTENSION);
	writeStub($srcInc, $stubsDir, $rel, $ext);
	++$written;
}

echo "Generated {$written} stub files in stubs/\n";

function writeStub(string $srcInc, string $stubsDir, string $rel, string $ext): void
{
	$srcFile = $srcInc . '/' . $rel;
	if (!\is_file($srcFile)) {
		fwrite(STDERR, "skip missing file: {$rel}\n");
		return;
	}

	$destRel = \preg_replace('/\.inc$/', '.php', $rel) ?? $rel;
	$destFile = $stubsDir . '/' . $destRel;
	$destParent = \dirname($destFile);
	if (!\is_dir($destParent)) {
		\mkdir($destParent, 0755, true);
	}

	$source = \file_get_contents($srcFile);
	$stub = transformToStub($source);
	\file_put_contents($destFile, $stub);
}

function transformToStub(string $source): string
{
	$source = unwrapFunctionExistsGuards($source);
	$source = stripFunctionBodies($source);
	$source = \preg_replace("/\n{3,}/", "\n\n", $source) ?? $source;

	return \rtrim($source) . "\n";
}

function unwrapFunctionExistsGuards(string $code): string
{
	while (\preg_match('/if\s*\(\s*!\\\\function_exists\([^)]+\)\s*\)\s*\{/s', $code, $m, PREG_OFFSET_CAPTURE)) {
		$start = $m[0][1];
		$bracePos = $start + \strlen($m[0][0]) - 1;
		$innerStart = $bracePos + 1;
		$depth = 1;
		$pos = $innerStart;
		$len = \strlen($code);
		while ($pos < $len && $depth > 0) {
			$c = $code[$pos];
			if ($c === '{') {
				++$depth;
			} elseif ($c === '}') {
				--$depth;
			}
			++$pos;
		}
		$inner = \substr($code, $innerStart, $pos - $innerStart - 1);
		$inner = \preg_replace('/^\s+/m', '', $inner) ?? $inner;
		$code = \substr($code, 0, $start) . $inner . \substr($code, $pos);
	}

	return $code;
}

function stripFunctionBodies(string $code): string
{
	$tokens = \token_get_all($code);
	$result = '';
	$i = 0;
	$n = \count($tokens);

	while ($i < $n) {
		$token = $tokens[$i];

		if (\is_array($token) && $token[0] === T_FUNCTION) {
			[$result, $i] = copyUntilBraceOrSemicolon($tokens, $i, $n, $result, true);
			continue;
		}

		$result .= \is_array($token) ? $token[1] : $token;
		++$i;
	}

	return $result;
}

/**
 * @param list<mixed> $tokens
 * @return array{0: string, 1: int}
 */
function copyUntilBraceOrSemicolon(
	array $tokens,
	int $i,
	int $n,
	string $result,
	bool $isFunction,
): array {
	$token = $tokens[$i];
	$result .= \is_array($token) ? $token[1] : $token;
	++$i;

	while ($i < $n) {
		$token = $tokens[$i];

		if ($token === ';') {
			$result .= ';';
			++$i;
			break;
		}

		if ($token === '{') {
			$result .= ' {}';
			++$i;
			$depth = 1;
			while ($i < $n && $depth > 0) {
				$token = $tokens[$i];
				if ($token === '{') {
					++$depth;
				} elseif ($token === '}') {
					--$depth;
				}
				++$i;
			}
			break;
		}

		$result .= \is_array($token) ? $token[1] : $token;
		++$i;
	}

	return [$result, $i];
}

function removeTree(string $dir, array $preserveFiles = []): void
{
	$iterator = new RecursiveIteratorIterator(
		new RecursiveDirectoryIterator($dir, FilesystemIterator::SKIP_DOTS),
		RecursiveIteratorIterator::CHILD_FIRST,
	);
	foreach ($iterator as $fileInfo) {
		if ($fileInfo->isDir()) {
			\rmdir($fileInfo->getPathname());
			continue;
		}
		$basename = $fileInfo->getBasename();
		if (\in_array($basename, $preserveFiles, true)) {
			continue;
		}
		\unlink($fileInfo->getPathname());
	}
	if ($preserveFiles === []) {
		\rmdir($dir);
	}
}
