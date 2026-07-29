<?php
declare(strict_types=1);

use UfsrTest\Assert;
use UfsrTest\Runner;
use function UfsrTest\tempUfsrDir;
use raidkon\unified\exceptions\fs\NotFoundException;
use raidkon\unified\fs\Entity;
use raidkon\unified\fs\RegistryFiles;
use raidkon\unified\fs\provider\ufsr\Constants;
use raidkon\unified\fs\provider\ufsr\ContentStream;
use raidkon\unified\fs\provider\ufsr\EntityInfo;
use raidkon\unified\fs\FsRegistry;
use raidkon\unified\fs\provider\ufsr\UfsrFs;
use raidkon\unified\fs\Path;
use raidkon\unified\fs\interfaces\WriteMode;
use raidkon\unified\fs\WriteOption;

return static function (Runner $r): void {
	$r->run('pack registry + putContent + reopen', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addDir('vendor', 0, 0, 0755);
		$registry->addFile('vendor/foo.php', 1000, 1000, 0644, 0);
		$registry->addFile('vendor/bar.php', 0, 0, 0644, 5);
		$fs->initRegistryFiles($registry);
		$fs->startBuffering();
		Assert::same(13, $fs->putContent($fs->getRootDir() . '/vendor/foo.php', '<?php echo 1;'));
		$fs->stopBuffering();
		$ro = UfsrFs::fromFile($base, allowWrite: false);
		Assert::same('<?php echo 1;', $ro->getContent($ro->getRootDir() . '/vendor/foo.php'));
	});

	$r->run('FsInterface surface', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('readme.txt', 0, 0, 0644, 3);
		$fs->initRegistryFiles($registry);
		$fs->putContent($fs->getRootDir() . '/readme.txt', 'abc');
		$root = $fs->getRootDir();
		Assert::true($fs->isOwn($root));
		Assert::true($fs->isOwn($root . '/readme.txt'));
		Assert::true(!$fs->isOwn('/tmp/other'));
		$info = $fs->getInfo($root . '/readme.txt');
		Assert::true($info->isFile());
		Assert::same(3, $info->getSize());
		Assert::same('abc', $fs->getContent($root . '/readme.txt'));
		Assert::same('sha256:' . \hash('sha256', 'abc'), 'sha256:' . $fs->hash($root . '/readme.txt', 'sha256'));
		Assert::same($root . '/readme.txt', $fs->realpath($root . '/readme.txt'));
		Assert::true(!$fs->isUpload($root));
		Assert::true(!$fs->moveUpload($root, $root));
		Assert::true($fs->diskFreeSpace($root) !== false);
		Assert::true($fs->diskTotalSpace($root) !== false);
		Assert::true(!$fs->isBuffering());
		$fs->clearCache(null);
	});

	$r->run('open seek write', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('edit.bin', 0, 0, 0644, 5);
		$fs->initRegistryFiles($registry);
		$fs->putContent($fs->getRootDir() . '/edit.bin', 'hello');
		$stream = $fs->open($fs->getRootDir() . '/edit.bin', 'r+');
		Assert::notNull($stream);
		$stream->seek(1);
		$stream->write('X');
		$stream->close();
		Assert::same('hXllo', $fs->getContent($fs->getRootDir() . '/edit.bin'));
	});

	$r->run('open append modes', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('log.txt', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$path = $fs->getRootDir() . '/log.txt';
		$fs->putContent($path, 'base');

		$append = $fs->open($path, 'a');
		Assert::notNull($append);
		$append->write('!');
		$append->close();
		Assert::same('base!', $fs->getContent($path));

		$appendPlus = $fs->open($path, 'a+');
		Assert::notNull($appendPlus);
		$appendPlus->seek(0);
		Assert::same('base!', $appendPlus->read(0));
		$appendPlus->write('?');
		$appendPlus->close();
		Assert::same('base!?', $fs->getContent($path));
	});

	$r->run('open r+ eof append without full load', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('big.bin', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$path = $fs->getRootDir() . '/big.bin';
		$body = \str_repeat('A', 64 * 1024);
		$fs->putContent($path, $body);

		$stream = $fs->open($path, 'r+');
		Assert::notNull($stream);
		$stream->seek(0, SEEK_END);
		$stream->write('Z');
		$stream->close();
		Assert::same($body . 'Z', $fs->getContent($path));
	});

	$r->run('append putContent', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('log.txt', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$path = $fs->getRootDir() . '/log.txt';
		$fs->putContent($path, 'a');
		$fs->putContent($path, 'b', new WriteOption(mode: WriteMode::Append));
		Assert::same('ab', $fs->getContent($path));
	});

	$r->run('mkdir chmod chown unlink', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$fs->initRegistryFiles($registry);
		$fs->mkdir($fs->getRootDir() . '/newdir');
		$fs->setChmod($fs->getRootDir() . '/newdir', 0700);
		$fs->setChown($fs->getRootDir() . '/newdir', 1000);
		$fs->setChgrp($fs->getRootDir() . '/newdir', 1000);
		$fs->touch($fs->getRootDir() . '/newdir', 100, 100);
		$info = $fs->getInfo($fs->getRootDir() . '/newdir');
		Assert::true($info->isDir());
		Assert::same(0700, $info->getPerms());
	});

	$r->run('entities listing', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);
		FsRegistry::register($fs->getRootDir(), $fs);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addDir('vendor', 0, 0, 0755);
		$registry->addFile('vendor/a.php', 0, 0, 0644, 0);
		$registry->addFile('vendor/b.php', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$it = $fs->entities($fs->getRootDir());
		$names = [];
		foreach ($it as $entity) {
			Assert::true($entity instanceof Entity);
			$names[] = $entity->getPath()->getInfo()->getBasename() ?? '';
		}
		Assert::true(\in_array('vendor', $names, true));
		$vit = $fs->entities($fs->getRootDir() . '/vendor');
		$count = 0;
		foreach ($vit as $_) {
			$count++;
		}
		Assert::same(2, $count);
	});

	$r->run('read-only deny write', static function (): void {
		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$w = UfsrFs::fromFile($base, allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('x', 0, 0, 0644, 0);
		$w->initRegistryFiles($registry);
		$w->putContent($w->getRootDir() . '/x', '1');
		$ro = UfsrFs::fromFile($base, allowWrite: false);
		Assert::null($ro->putContent($ro->getRootDir() . '/x', '2'));
	});

	$r->run('not found', static function (): void {
		$dir = tempUfsrDir();
		$fs = UfsrFs::fromFile($dir . '/app.ufsr', allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$fs->initRegistryFiles($registry);
		Assert::throws(
			static fn () => $fs->getInfo($fs->getRootDir() . '/missing'),
			NotFoundException::class,
		);
		Assert::throws(
			static fn () => $fs->getInfo('/outside'),
			NotFoundException::class,
		);
	});

	$r->run('ContentStream modes', static function (): void {
		$s = ContentStream::of('hello', 'r+', 'mem://x');
		$s->seek(1);
		$s->write('X');
		$s->seek(0);
		Assert::same('hXllo', $s->read(5));
		Assert::true($s->isSeekable());
		Assert::true($s->isReadable());
		Assert::true($s->isWritable());
		$s->flush();
		$s->close();
		Assert::true($s->isClosed());
		$a = ContentStream::of('base', 'a+b', 'mem://append');
		$a->write('!');
		$a->seek(0);
		Assert::same('base!', $a->read(0));
		$w = ContentStream::of('old', 'w+', 'mem://truncate');
		$w->write('new');
		$w->seek(0);
		Assert::same('new', $w->read(0));

		$calls = 0;
		$hybrid = ContentStream::backing(
			5,
			static function (int $offset, int $length) use (&$calls): string {
				$calls++;

				return \substr('hello', $offset, $length);
			},
			'a+',
			'mem://hybrid',
			null,
			static fn (string $chunk): bool => true,
		);
		Assert::same(0, $calls);
		$hybrid->write('!');
		Assert::same(0, $calls);
		$hybrid->seek(0);
		Assert::same(1, $calls);
		Assert::same('hello', $hybrid->read(0));
		$hybrid->close();
		Assert::same(1, $calls);
	});

	$r->run('EntityInfo flags', static function (): void {
		$now = \time();
		$entry = new \raidkon\unified\fs\provider\ufsr\ResolvedEntry(
			'f',
			Constants::CHILD_TYPE_FILE,
			0o644,
			0,
			0,
			$now,
			$now,
			$now,
			5,
			100,
			50,
			25,
		);
		$info = new EntityInfo(Path::of('/container/app/f'), $entry, null, true);
		Assert::true($info->exists());
		Assert::true($info->isReadable());
		Assert::true($info->isWritable());
		Assert::notNull($info->getStat());
	});

	$r->run('unsupported ops', static function (): void {
		$dir = tempUfsrDir();
		$fs = UfsrFs::fromFile($dir . '/app.ufsr', allowWrite: true);
		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$registry->addFile('a', 0, 0, 0644, 0);
		$fs->initRegistryFiles($registry);
		$p = $fs->getRootDir() . '/a';
		Assert::true($fs->renameTo($p, $fs->getRootDir() . '/a2') === true);
		Assert::true($fs->copyTo($fs->getRootDir() . '/a2', $fs->getRootDir() . '/a3') === true);
		Assert::true($fs->linkTo($p, $p . '2') === false);
		Assert::true($fs->symlinkTo($fs->getRootDir() . '/sym', 'target') === true);
		Assert::true($fs->setChown($fs->getRootDir() . '/a2', 'root') === false);
	});
};
