<?php
declare(strict_types=1);

use UfsrTest\Assert;
use UfsrTest\Harness;
use UfsrTest\Runner;
use raidkon\unified\exceptions\fs\NotFoundException;
use raidkon\unified\fs\DirOption;
use raidkon\unified\fs\interfaces\WriteMode;
use raidkon\unified\fs\WriteOption;
use raidkon\unified\fs\provider\ufsr\UfsrFs;

return static function (Runner $r): void {
	$contentSizes = [
		'0' => 0,
		'1b' => 1,
		'2b' => 2,
		'3b' => 3,
		'7b' => 7,
		'8b' => 8,
		'15b' => 15,
		'16b' => 16,
		'31b' => 31,
		'32b' => 32,
		'63b' => 63,
		'64b' => 64,
		'127b' => 127,
		'128b' => 128,
		'255b' => 255,
		'256b' => 256,
		'511b' => 511,
		'512b' => 512,
		'1k' => 1024,
		'1k_m1' => 1023,
		'2k' => 2048,
		'2k_m1' => 2047,
		'4k' => 4096,
		'4k_m1' => 4095,
		'8k' => 8192,
		'8k_m1' => 8191,
		'16k' => 16384,
		'16k_m1' => 16383,
		'32k' => 32768,
		'64k' => 65536,
	];

	$r->runCases('putContent/immediate', $contentSizes, static function (int $size, string|int $name): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'data/' . $name . '.bin');
		$payload = Harness::payload($size, (int) \crc32((string) $name));
		Assert::same($size, $ctx['fs']->putContent($path, $payload));
		Assert::same($payload, $ctx['fs']->getContent($path));
		Assert::same($size, $ctx['fs']->getInfo($path)->getSize());
	});

	$r->runCases('putContent/buffered', $contentSizes, static function (int $size, string|int $name): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'buf/' . $name . '.bin');
		$payload = Harness::payload($size, (int) \crc32('buf' . $name));
		$ctx['fs']->startBuffering();
		Assert::same($size, $ctx['fs']->putContent($path, $payload));
		$ctx['fs']->stopBuffering();
		Assert::same($payload, $ctx['fs']->getContent($path));
	});

	$r->runCases('putContent/reopen-read', $contentSizes, static function (int $size, string|int $name): void {
		if ($size > 32768) {
			return;
		}
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'reopen/' . $name . '.bin');
		$payload = Harness::payload($size, 7);
		$ctx['fs']->putContent($path, $payload);
		$ro = Harness::reopen($ctx, false);
		Assert::same($payload, $ro->getContent(Harness::p($ctx, 'reopen/' . $name . '.bin')));
	});

	$hashAlgos = ['md5', 'sha1', 'sha256', 'sha512', 'crc32'];
	$hashBodies = ['', 'a', 'abc', 'The quick brown fox', Harness::payload(512, 3)];
	$hashCases = [];
	foreach ($hashAlgos as $algo) {
		foreach ($hashBodies as $i => $body) {
			$hashCases[$algo . '/' . $i] = [$algo, $body];
		}
	}
	$r->runCases('hash', $hashCases, static function (array $pair): void {
		[$algo, $body] = $pair;
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'h.dat');
		$ctx['fs']->putContent($path, $body);
		Assert::same(\hash($algo, $body), $ctx['fs']->hash($path, $algo));
	});

	$chmodModes = [
		0, 0400, 0200, 0100, 0404, 0600, 0640, 0644, 0664, 0666,
		0700, 0744, 0750, 0755, 0775, 0777, 04755, 02000, 01000, 00666,
	];
	$r->runCases('chmod/file', $chmodModes, static function (int $mode): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, 'x');
		Assert::true($ctx['fs']->setChmod($path, $mode) === true);
		Assert::same($mode & 0o7777, $ctx['fs']->getInfo($path)->getPerms());
	});

	$r->runCases('chmod/dir', $chmodModes, static function (int $mode): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'd');
		Assert::true($ctx['fs']->mkdir($path) === true);
		Assert::true($ctx['fs']->setChmod($path, $mode) === true);
		Assert::same($mode & 0o7777, $ctx['fs']->getInfo($path)->getPerms());
	});

	$chownCases = [];
	for ($uid = 0; $uid < 20; $uid++) {
		$chownCases['uid' . $uid] = $uid;
	}
	$r->runCases('chown', $chownCases, static function (int $uid): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, 'u');
		Assert::true($ctx['fs']->setChown($path, $uid) === true);
		Assert::same($uid, $ctx['fs']->getInfo($path)->getOwner());
	});

	$chgrpCases = [];
	for ($gid = 0; $gid < 20; $gid++) {
		$chgrpCases['gid' . $gid] = $gid;
	}
	$r->runCases('chgrp', $chgrpCases, static function (int $gid): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, 'g');
		Assert::true($ctx['fs']->setChgrp($path, $gid) === true);
		Assert::same($gid, $ctx['fs']->getInfo($path)->getGroup());
	});

	$touchTimes = [];
	for ($t = 1; $t <= 15; $t++) {
		$touchTimes['t' . $t] = $t * 1_000_000;
	}
	$r->runCases('touch/existing', $touchTimes, static function (int $mtime): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, 't');
		Assert::true($ctx['fs']->touch($path, $mtime, $mtime + 1) === true);
		Assert::same($mtime, $ctx['fs']->getInfo($path)->getModificationTime());
	});

	$r->runCases('touch/create', $touchTimes, static function (int $mtime): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'new/touch-' . $mtime);
		$ctx['fs']->mkdir(Harness::p($ctx, 'new'), new DirOption(recursive: false));
		Assert::true($ctx['fs']->touch($path, $mtime) === true);
		Assert::true($ctx['fs']->getInfo($path)->isFile());
	});

	$mkdirPaths = [
		'a', 'ab', 'dir-a', 'dir_b', 'dir.c', 'UPPER', 'MiXeD',
		'level1/level2', 'x/y/z', 'deep/a/b/c/d', 'with-dash/inner',
		'nums/123', 'dots/a.b.c', 'unicode-lite/naive',
	];
	$r->runCases('mkdir/flat', $mkdirPaths, static function (string $rel): void {
		$ctx = Harness::fresh();
		$parent = \dirname($rel);
		if ($parent !== '.' && $parent !== '') {
			$ctx['fs']->mkdir(Harness::p($ctx, $parent), new DirOption(recursive: true));
		}
		Assert::true($ctx['fs']->mkdir(Harness::p($ctx, $rel)) === true);
		Assert::true($ctx['fs']->getInfo(Harness::p($ctx, $rel))->isDir());
	});

	$recursiveDepths = [];
	for ($d = 1; $d <= 12; $d++) {
		$recursiveDepths['depth' . $d] = $d;
	}
	$r->runCases('mkdir/recursive', $recursiveDepths, static function (int $depth): void {
		$ctx = Harness::fresh();
		$parts = [];
		for ($i = 0; $i < $depth; $i++) {
			$parts[] = 'd' . $i;
		}
		$rel = \implode('/', $parts);
		Assert::true($ctx['fs']->mkdir(Harness::p($ctx, $rel), new DirOption(recursive: true)) === true);
		Assert::true($ctx['fs']->getInfo(Harness::p($ctx, $rel))->isDir());
	});

	$renameCases = [];
	$fileNames = ['a', 'b', 'old', 'file.txt', 'data.bin', 'x', 'y', 'src', 'dst'];
	foreach ($fileNames as $src) {
		foreach ($fileNames as $dst) {
			if ($src !== $dst) {
				$renameCases[$src . '->' . $dst] = [$src, $dst];
			}
		}
	}
	$r->runCases('rename/file', \array_slice($renameCases, 0, 40, true), static function (array $pair): void {
		[$src, $dst] = $pair;
		$ctx = Harness::fresh();
		$ctx['fs']->putContent(Harness::p($ctx, $src), 'R-' . $src);
		Assert::true($ctx['fs']->renameTo(Harness::p($ctx, $src), Harness::p($ctx, $dst)) === true);
		Assert::null($ctx['fs']->realpath(Harness::p($ctx, $src)));
		Assert::same('R-' . $src, $ctx['fs']->getContent(Harness::p($ctx, $dst)));
	});

	$copyCases = [];
	for ($i = 0; $i < 30; $i++) {
		$copyCases['copy' . $i] = $i;
	}
	$r->runCases('copy/file', $copyCases, static function (int $i): void {
		$ctx = Harness::fresh();
		$src = Harness::p($ctx, 'src' . $i);
		$dst = Harness::p($ctx, 'dst' . $i);
		$body = 'copy-' . $i;
		$ctx['fs']->putContent($src, $body);
		Assert::true($ctx['fs']->copyTo($src, $dst) === true);
		Assert::same($body, $ctx['fs']->getContent($dst));
		Assert::same($body, $ctx['fs']->getContent($src));
	});

	$symlinkCases = [];
	for ($i = 0; $i < 25; $i++) {
		$symlinkCases['sym' . $i] = ['target' . $i, 'link' . $i];
	}
	$r->runCases('symlink', $symlinkCases, static function (array $pair): void {
		[$target, $linkName] = $pair;
		$ctx = Harness::fresh();
		$link = Harness::p($ctx, $linkName);
		Assert::true($ctx['fs']->symlinkTo($link, $target) === true);
		Assert::true($ctx['fs']->getInfo($link)->isLink());
		Assert::same($target, $ctx['fs']->getContent($link));
	});

	$unlinkCases = [];
	for ($i = 0; $i < 25; $i++) {
		$unlinkCases['file' . $i] = $i;
	}
	$r->runCases('unlink', $unlinkCases, static function (int $i): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f' . $i);
		$ctx['fs']->putContent($path, (string) $i);
		Assert::true($ctx['fs']->unlink($path) === true);
		Assert::null($ctx['fs']->realpath($path));
	});

	$r->runCases('rmdir/empty', $mkdirPaths, static function (string $rel): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'rmdir-' . $rel);
		$parent = \dirname('rmdir-' . $rel);
		if ($parent !== '.' && $parent !== '') {
			$ctx['fs']->mkdir(Harness::p($ctx, $parent), new DirOption(recursive: true));
		}
		$ctx['fs']->mkdir($path);
		Assert::true($ctx['fs']->rmdir($path) === true);
		Assert::null($ctx['fs']->realpath($path));
	});

	$r->runCases('rmdir/not-empty-fail', $recursiveDepths, static function (int $depth): void {
		if ($depth < 2) {
			return;
		}
		$ctx = Harness::fresh();
		$parts = [];
		for ($i = 0; $i < $depth; $i++) {
			$parts[] = 'e' . $i;
		}
		$rel = \implode('/', $parts);
		$ctx['fs']->mkdir(Harness::p($ctx, $rel), new DirOption(recursive: true));
		$ctx['fs']->putContent(Harness::p($ctx, $rel . '/child'), 'x');
		Assert::true($ctx['fs']->rmdir(Harness::p($ctx, $parts[0])) === false);
	});

	$openModes = ['r', 'rb', 'r+', 'rb+', 'w', 'wb', 'w+', 'wb+', 'a', 'ab', 'a+', 'ab+'];
	$r->runCases('open/existing-read', $openModes, static function (string $mode): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'open.dat');
		$ctx['fs']->putContent($path, 'OPEN');
		$stream = $ctx['fs']->open($path, $mode);
		if (\str_contains($mode, 'w') && !\str_contains($mode, '+') && !\str_contains($mode, 'a')) {
			Assert::notNull($stream);

			return;
		}
		if (\str_contains($mode, 'r') || \str_contains($mode, '+') || \str_contains($mode, 'a')) {
			Assert::notNull($stream);
			if (\str_contains($mode, 'w') && !\str_contains($mode, 'a')) {
				Assert::same('', $stream->read(0));
			} else {
				Assert::same('OPEN', $stream->read(0));
			}
			$stream->close();
		}
	});

	$r->runCases('open/create-write', ['w', 'wb', 'w+', 'wb+', 'a', 'ab', 'a+', 'ab+'], static function (string $mode): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'new/' . $mode . '.dat');
		$ctx['fs']->mkdir(Harness::p($ctx, 'new'));
		$stream = $ctx['fs']->open($path, $mode);
		Assert::notNull($stream);
		$stream->write('NEW');
		$stream->close();
		Assert::same('NEW', $ctx['fs']->getContent($path));
	});

	$appendCases = [];
	for ($i = 0; $i < 20; $i++) {
		$appendCases['n' . $i] = $i;
	}
	$r->runCases('append/putContent', $appendCases, static function (int $n): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'log.txt');
		$expected = '';
		for ($i = 0; $i <= $n; $i++) {
			$chunk = (string) $i;
			if ($i === 0) {
				$ctx['fs']->putContent($path, $chunk);
			} else {
				$ctx['fs']->putContent($path, $chunk, new WriteOption(mode: WriteMode::Append));
			}
			$expected .= $chunk;
		}
		Assert::same($expected, $ctx['fs']->getContent($path));
	});

	$overwritePairs = [
		'shrink' => [100, 10],
		'shrink1' => [50, 1],
		'same' => [32, 32],
		'grow' => [10, 100],
		'grow1' => [1, 200],
		'empty' => [10, 0],
		'from-empty' => [0, 50],
		'4k-down' => [4096, 100],
		'4k-up' => [100, 4096],
		'8k-down' => [8192, 512],
	];
	$r->runCases('overwrite/in-place', $overwritePairs, static function (array $pair): void {
		[$from, $to] = $pair;
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'ow.bin');
		$ctx['fs']->putContent($path, Harness::payload($from, 1));
		$new = Harness::payload($to, 2);
		$ctx['fs']->putContent($path, $new);
		Assert::same($new, $ctx['fs']->getContent($path));
		Assert::same($to, $ctx['fs']->getInfo($path)->getSize());
	});

	$entityCounts = [];
	for ($n = 0; $n <= 20; $n++) {
		$entityCounts['n' . $n] = $n;
	}
	$r->runCases('entities/count', $entityCounts, static function (int $n): void {
		$ctx = Harness::fresh();
		for ($i = 0; $i < $n; $i++) {
			$ctx['fs']->putContent(Harness::p($ctx, 'e' . $i), (string) $i);
		}
		$count = 0;
		foreach ($ctx['fs']->entities($ctx['root']) as $_) {
			$count++;
		}
		Assert::same($n, $count);
	});

	$isOwnCases = [
		'root' => ['', true],
		'file' => ['f', true],
		'nested' => ['a/b/c', true],
		'outside' => ['/tmp/outside', false],
		'other-mount' => ['/other/app/x', false],
		'prefix-trap' => ['/container/appX', false],
		'root-alone' => ['/container/app', true],
	];
	$r->runCases('isOwn', $isOwnCases, static function (array $pair): void {
		[$rel, $expected] = $pair;
		$ctx = Harness::fresh();
		$path = $rel === '' ? $ctx['root'] : ($rel[0] === '/' ? $rel : Harness::p($ctx, $rel));
		Assert::true($ctx['fs']->isOwn($path) === $expected);
	});

	$realpathCases = [];
	for ($i = 0; $i < 20; $i++) {
		$realpathCases['f' . $i] = 'files/f' . $i;
	}
	$r->runCases('realpath', $realpathCases, static function (string $rel): void {
		$ctx = Harness::fresh();
		$ctx['fs']->mkdir(Harness::p($ctx, 'files'));
		$ctx['fs']->putContent(Harness::p($ctx, $rel), 'rp');
		Assert::same(Harness::p($ctx, $rel), $ctx['fs']->realpath(Harness::p($ctx, $rel)));
	});

	$readOnlyDeny = [
		'putContent' => static fn (UfsrFs $fs, string $p) => $fs->putContent($p, 'x'),
		'unlink' => static fn (UfsrFs $fs, string $p) => $fs->unlink($p),
		'mkdir' => static fn (UfsrFs $fs, string $p) => $fs->mkdir($p . '/ro'),
		'touch' => static fn (UfsrFs $fs, string $p) => $fs->touch($p . '/new'),
		'setChmod' => static fn (UfsrFs $fs, string $p) => $fs->setChmod($p, 0600),
		'setChown' => static fn (UfsrFs $fs, string $p) => $fs->setChown($p, 1),
		'setChgrp' => static fn (UfsrFs $fs, string $p) => $fs->setChgrp($p, 1),
		'renameTo' => static fn (UfsrFs $fs, string $p) => $fs->renameTo($p, $p . '2'),
		'copyTo' => static fn (UfsrFs $fs, string $p) => $fs->copyTo($p, $p . '-copy'),
		'symlinkTo' => static fn (UfsrFs $fs, string $p) => $fs->symlinkTo($p . '-sym', 't'),
		'rmdir' => static fn (UfsrFs $fs, string $p) => $fs->rmdir($p),
	];
	$r->runCases('read-only/deny', $readOnlyDeny, static function (callable $op, string $name): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, '1');
		$ctx['fs']->mkdir(Harness::p($ctx, 'dir'));
		$ro = Harness::reopen($ctx, false);
		$result = $name === 'rmdir'
			? $op($ro, Harness::p($ctx, 'dir'))
			: $op($ro, $path);
		Assert::null($result);
	});

	$diskCases = ['after-init', 'after-write', 'after-mkdir', 'after-delete', 'after-reopen'];
	$r->runCases('disk-space', $diskCases, static function (string $phase): void {
		$ctx = Harness::fresh();
		if ($phase === 'after-write' || $phase === 'after-delete' || $phase === 'after-reopen') {
			$ctx['fs']->putContent(Harness::p($ctx, 'd'), Harness::payload(4096, 1));
		}
		if ($phase === 'after-mkdir') {
			$ctx['fs']->mkdir(Harness::p($ctx, 'bigdir'));
		}
		if ($phase === 'after-delete') {
			$ctx['fs']->unlink(Harness::p($ctx, 'd'));
		}
		$fs = $phase === 'after-reopen' ? Harness::reopen($ctx) : $ctx['fs'];
		Assert::true($fs->diskTotalSpace($ctx['root']) !== false);
		Assert::true($fs->diskFreeSpace($ctx['root']) !== false);
	});

	$invalidOwner = ['root', 'nobody', 'www-data', '0x10', ''];
	$r->runCases('chown/invalid-string', $invalidOwner, static function (string $name): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, 'x');
		Assert::true($ctx['fs']->setChown($path, $name) === false);
	});

	$r->runCases('chgrp/invalid-string', $invalidOwner, static function (string $name): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'f');
		$ctx['fs']->putContent($path, 'x');
		Assert::true($ctx['fs']->setChgrp($path, $name) === false);
	});

	$linkToCases = [];
	for ($i = 0; $i < 10; $i++) {
		$linkToCases['n' . $i] = $i;
	}
	$r->runCases('linkTo/unsupported', $linkToCases, static function (int $i): void {
		$ctx = Harness::fresh();
		$src = Harness::p($ctx, 'a' . $i);
		$dst = Harness::p($ctx, 'b' . $i);
		$ctx['fs']->putContent($src, 'x');
		Assert::true($ctx['fs']->linkTo($src, $dst) === false);
	});

	$notFoundCases = [
		'file' => 'missing.txt',
		'dir' => 'missing/dir',
		'nested' => 'a/b/c/missing',
	];
	$r->runCases('not-found/getInfo', $notFoundCases, static function (string $rel): void {
		$ctx = Harness::fresh();
		Assert::throws(
			static fn () => $ctx['fs']->getInfo(Harness::p($ctx, $rel)),
			NotFoundException::class,
		);
	});

	$fileNameCases = [
		'a', 'A', 'z9', 'file', 'file.txt', 'file.tar.gz', 'a-b', 'a_b', 'a.b',
		'UPPER', 'lower', 'MiXeD', '123', '0', 'x.y.z', 'long-name-' . \str_repeat('n', 40),
	];
	$r->runCases('file-names', $fileNameCases, static function (string $name): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'names/' . $name);
		$ctx['fs']->mkdir(Harness::p($ctx, 'names'));
		$body = 'name:' . $name;
		$ctx['fs']->putContent($path, $body);
		Assert::same($body, $ctx['fs']->getContent($path));
		Assert::same($name, $ctx['fs']->getInfo($path)->getPath()->getInfo()->getBasename());
	});

	$seekCases = [];
	for ($pos = 0; $pos < 16; $pos++) {
		$seekCases['pos' . $pos] = $pos;
	}
	$r->runCases('open/seek-write-byte', $seekCases, static function (int $pos): void {
		$ctx = Harness::fresh();
		$path = Harness::p($ctx, 'seek.bin');
		$original = Harness::payload(32, 0);
		$ctx['fs']->putContent($path, $original);
		$stream = $ctx['fs']->open($path, 'r+');
		Assert::notNull($stream);
		$stream->seek($pos);
		$stream->write('Z');
		$stream->close();
		$expected = \substr($original, 0, $pos) . 'Z' . \substr($original, $pos + 1);
		Assert::same($expected, $ctx['fs']->getContent($path));
	});

	$bufferOrderCases = [];
	for ($n = 2; $n <= 12; $n++) {
		$bufferOrderCases['files' . $n] = $n;
	}
	$r->runCases('buffering/multi-file-order', $bufferOrderCases, static function (int $n): void {
		$ctx = Harness::fresh();
		$ctx['fs']->startBuffering();
		for ($i = 0; $i < $n; $i++) {
			$ctx['fs']->putContent(Harness::p($ctx, 'b' . $i), 'B' . $i);
		}
		$ctx['fs']->stopBuffering();
		for ($i = 0; $i < $n; $i++) {
			Assert::same('B' . $i, $ctx['fs']->getContent(Harness::p($ctx, 'b' . $i)));
		}
	});

	$copyDirCases = [];
	for ($i = 0; $i < 10; $i++) {
		$copyDirCases['dir' . $i] = $i;
	}
	$r->runCases('copy/dir', $copyDirCases, static function (int $i): void {
		$ctx = Harness::fresh();
		$src = Harness::p($ctx, 'srcdir' . $i);
		$dst = Harness::p($ctx, 'dstdir' . $i);
		$ctx['fs']->mkdir($src);
		Assert::true($ctx['fs']->copyTo($src, $dst) === true);
		Assert::true($ctx['fs']->getInfo($dst)->isDir());
	});

	$renameDirCases = [];
	for ($i = 0; $i < 10; $i++) {
		$renameDirCases['dir' . $i] = $i;
	}
	$r->runCases('rename/dir', $renameDirCases, static function (int $i): void {
		$ctx = Harness::fresh();
		$src = Harness::p($ctx, 'old' . $i);
		$dst = Harness::p($ctx, 'new' . $i);
		$ctx['fs']->mkdir($src);
		Assert::true($ctx['fs']->renameTo($src, $dst) === true);
		Assert::true($ctx['fs']->getInfo($dst)->isDir());
		Assert::null($ctx['fs']->realpath($src));
	});
};
