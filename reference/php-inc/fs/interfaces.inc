<?php
declare(strict_types=1);

/** Load reference interfaces from extension-dir (not __DIR__ — compile-to-/tmp safe). */
$extIfaceDir = \rtrim((string) \ini_get('extension_dir'), '/') . '/fs/interfaces';
$ifaceDir = \is_dir($extIfaceDir) ? $extIfaceDir : '/tmp/fs/interfaces';
foreach ([
	'PathMode.php',
	'PathType.php',
	'WriteMode.php',
	'WriteConflictPolicy.php',
	'CreateParentsPolicy.php',
	'AtomicWriteStrategy.php',
	'RegistryEntryType.php',
	'StatInfoInterface.php',
	'ReadOptionInterface.php',
	'WriteOptionInterface.php',
	'OpenOptionInterface.php',
	'HashOptionInterface.php',
	'FinderOptionInterface.php',
	'EntitiesOptionInterface.php',
	'IteratorOptionInterface.php',
	'DirOptionInterface.php',
	'EntityInfoInterface.php',
	'PathInfoInterface.php',
	'EntityInterface.php',
	'PathIteratorInterface.php',
	'PathInterface.php',
	'FinderInterface.php',
	'FsInterface.php',
	'RegistryEntryInterface.php',
	'RegistryFilesMutatorInterface.php',
	'RegistryFilesInterface.php',
	'AliasRegistryInterface.php',
	'FsRegistryInterface.php',
] as $file) {
	$path = $ifaceDir . '/' . $file;
	if (!\is_file($path)) {
		$path = __DIR__ . '/interfaces/' . $file;
	}
	require_once $path;
}

$extFsDir = \rtrim((string) \ini_get('extension_dir'), '/') . '/fs';
$fsDir = \is_dir($extFsDir) ? $extFsDir : __DIR__;
foreach ([
	'DirOption.php',
	'EntitiesOption.php',
	'FinderOption.php',
	'HashOption.php',
	'IteratorOption.php',
	'OpenOption.php',
	'ReadOption.php',
	'WriteOption.php',
	'StatInfo.php',
] as $file) {
	$path = $fsDir . '/' . $file;
	if (!\is_file($path)) {
		$path = __DIR__ . '/' . $file;
	}
	require_once $path;
}

$registryEntryPath = $fsDir . '/RegistryEntry.inc';
if (!\is_file($registryEntryPath)) {
	$registryEntryPath = __DIR__ . '/RegistryEntry.inc';
}
require_once $registryEntryPath;

$registryFilesPath = $fsDir . '/RegistryFiles.inc';
if (!\is_file($registryFilesPath)) {
	$registryFilesPath = __DIR__ . '/RegistryFiles.inc';
}
require_once $registryFilesPath;

$registryFilesInitPath = $fsDir . '/RegistryFilesInit.inc';
if (!\is_file($registryFilesInitPath)) {
	$registryFilesInitPath = __DIR__ . '/RegistryFilesInit.inc';
}
require_once $registryFilesInitPath;
