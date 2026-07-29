<?php
declare(strict_types=1);

use UfsrTest\Assert;
use UfsrTest\Runner;
use function UfsrTest\tempUfsrDir;
use raidkon\unified\fs\FsRegistry;
use raidkon\unified\fs\RegistryFiles;
use raidkon\unified\fs\provider\ufsr\UfsrFs;

return static function (Runner $r): void {
	$r->run('buffered putContent read-only reopen', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('payload.php', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$body = \str_repeat('X', 8192);
		$fs->startBuffering();
		Assert::same(8192, $fs->putContent($fs->getRootDir() . '/payload.php', $body));
		$fs->stopBuffering();

		$ro = UfsrFs::fromFile($base, allowWrite: false);
		FsRegistry::register($ro->getRootDir(), $ro);
		Assert::same($body, $ro->getContent($ro->getRootDir() . '/payload.php'));
		Assert::true(\count(\iterator_to_array($ro->entities($ro->getRootDir()))) > 0);
	});

	$r->run('sequential sessions after reopen', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('a.php', 0, 0, 0644, 0);
		$registry->addFile('b.php', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$fs->startBuffering();
		Assert::same(1, $fs->putContent($fs->getRootDir() . '/a.php', 'A'));
		$fs->stopBuffering();

		$fs2 = UfsrFs::fromFile($base, allowWrite: true);
		$fs2->startBuffering();
		Assert::same(1, $fs2->putContent($fs2->getRootDir() . '/b.php', 'B'));
		$fs2->stopBuffering();
		Assert::same('A', $fs2->getContent($fs2->getRootDir() . '/a.php'));
		Assert::same('B', $fs2->getContent($fs2->getRootDir() . '/b.php'));
	});

	$r->run('unlink file', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('gone.txt', 0, 0, 0644, 3);
		$fs->initRegistryFiles($registry);
		$path = $fs->getRootDir() . '/gone.txt';
		$fs->putContent($path, 'bye');
		Assert::true($fs->unlink($path) === true);
		Assert::null($fs->realpath($path));
	});

	$r->run('parallel putContent staging', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('a.txt', 0, 0, 0644, 0);
		$registry->addFile('b.txt', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$fs->startBuffering();
		$fs->putContent($fs->getRootDir() . '/a.txt', 'A');
		$fs->putContent($fs->getRootDir() . '/b.txt', 'B');
		$fs->stopBuffering();
		Assert::same('A', $fs->getContent($fs->getRootDir() . '/a.txt'));
		Assert::same('B', $fs->getContent($fs->getRootDir() . '/b.txt'));
	});
};
