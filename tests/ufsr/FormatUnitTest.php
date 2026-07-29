<?php
declare(strict_types=1);

use UfsrTest\Assert;
use UfsrTest\Runner;
use raidkon\unified\fs\provider\ufsr\Constants;
use raidkon\unified\fs\provider\ufsr\Image;
use raidkon\unified\fs\provider\ufsr\InternalPath;
use raidkon\unified\fs\provider\ufsr\PackSession;
use raidkon\unified\fs\provider\ufsr\PathHasher;
use raidkon\unified\fs\provider\ufsr\Superblock;
use raidkon\unified\fs\provider\ufsr\Wire;

return static function (Runner $r): void {
	$r->run('Wire pack/u64/u32', static function (): void {
		Assert::same(42, Wire::u64le(Wire::packU64le(42), 0));
		Assert::same(7, Wire::u32le(Wire::packU32le(7), 0));
	});

	$r->run('InternalPath norm/present', static function (): void {
		Assert::same('', InternalPath::norm(''));
		Assert::same('vendor/foo.php', InternalPath::norm('/vendor/foo.php'));
		Assert::same('vendor/foo.php', InternalPath::toInternal('/container/app', '/container/app/vendor/foo.php'));
		Assert::same('/container/app/vendor/foo.php', InternalPath::fromInternal('/container/app', 'vendor/foo.php'));
		Assert::same('foo.php', InternalPath::basename('vendor/foo.php'));
		Assert::same('vendor', InternalPath::dirname('vendor/foo.php'));
	});

	$r->run('PathHasher stable', static function (): void {
		$h1 = PathHasher::hash('a.php', 99);
		$h2 = PathHasher::hash('a.php', 99);
		Assert::true($h1 === $h2);
	});

	$r->run('Superblock roundtrip', static function (): void {
		$path = \sys_get_temp_dir() . '/ufsr-sb-' . \bin2hex(\random_bytes(4)) . '.ufsr';
		$image = new Image($path, true);
		$sb = new Superblock(4096, 8192, 64, 16_384, 32_768, 65_536);
		$sb->write($image);
		$back = Superblock::read($image);
		Assert::same(4096, $back->rootPageOffset);
		Assert::same(8192, $back->indexPageOffset);
		Assert::same(65_536, $back->size);
		@\unlink($path);
	});

	$r->run('PackSession stage', static function (): void {
		$s = new PackSession(true);
		$s->stage('a.php', 'data');
		Assert::same(['a.php'], $s->sortedPaths());
		Assert::same('data', $s->take('a.php'));
		$s->close();
		Assert::true(!$s->isActive());
	});
};
