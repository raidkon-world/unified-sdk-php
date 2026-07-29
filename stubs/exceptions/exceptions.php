<?php
declare(strict_types=1);

/** Raidkon Unified — базовые исключения пакета. */
namespace raidkon\unified\exceptions {

if (!\class_exists(__NAMESPACE__ . '\\Exception', false)) {
	class Exception extends \Exception
	{
	}
}

if (!\class_exists(__NAMESPACE__ . '\\RuntimeException', false)) {
	class RuntimeException extends \RuntimeException
	{
	}
}

}

namespace {

$extFsExcDir = \rtrim((string) \ini_get('extension_dir'), '/') . '/exceptions/fs';
$fsExcDir = \is_dir($extFsExcDir) ? $extFsExcDir : '/tmp/exceptions/fs';
$base = $fsExcDir . '/Exception.php';
if (\is_file($base)) {
	require_once $base;
}
foreach (\glob($fsExcDir . '/*.php') ?: [] as $file) {
	if ($file === $base) {
		continue;
	}
	require_once $file;
}

$extExecExcDir = \rtrim((string) \ini_get('extension_dir'), '/') . '/exceptions/exec';
$execExcDir = \is_dir($extExecExcDir) ? $extExecExcDir : '/tmp/exceptions/exec';
$execBase = $execExcDir . '/Exception.php';
if (\is_file($execBase)) {
	require_once $execBase;
}
foreach (\glob($execExcDir . '/*.php') ?: [] as $file) {
	if ($file === $execBase) {
		continue;
	}
	require_once $file;
}

}
