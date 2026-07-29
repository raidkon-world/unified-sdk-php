<?php
declare(strict_types=1);

use UfsrTest\Assert;
use UfsrTest\Runner;
use function UfsrTest\tempUfsrDir;
use raidkon\unified\fs\RegistryFiles;
use raidkon\unified\fs\provider\ufsr\UfsrFs;

/**
 * Стресс initRegistryFiles: много файлов, шардирование по каталогам, index + children chains.
 *
 * Полный прогон (100k): UFSR_TEST_100K=1 php run-tests.php
 * Число файлов: UFSR_TEST_INIT_FILES=100000 (по умолчанию при UFSR_TEST_100K).
 */
return static function (Runner $r): void {
	$r->run('initRegistryFiles/100k-files', static function (): void {
		$fileCount = (int) (getenv('UFSR_TEST_INIT_FILES') ?: 100_000);
		if ($fileCount < 1) {
			throw new \RuntimeException('UFSR_TEST_INIT_FILES must be >= 1');
		}

		$filesPerDir = 1000;
		$dirCount = (int) \ceil($fileCount / $filesPerDir);

		$registry = new RegistryFiles();
		$registry->addDir('', 0, 0, 0755);
		$paths = [];
		for ($d = 0; $d < $dirCount; $d++) {
			$dirPath = \sprintf('bulk/%03d', $d);
			$registry->addDir($dirPath, 0, 0, 0755);
			$limit = \min($filesPerDir, $fileCount - ($d * $filesPerDir));
			for ($f = 0; $f < $limit; $f++) {
				$rel = \sprintf('%s/f%05d', $dirPath, $f);
				$registry->addFile($rel, 0, 0, 0644, 0);
				$paths[] = $rel;
			}
		}

		$dir = tempUfsrDir();
		$base = $dir . '/app.ufsr';
		$fs = UfsrFs::fromFile($base, allowWrite: true);

		$started = \microtime(true);
		$fs->initRegistryFiles($registry);
		$initSeconds = \microtime(true) - $started;

		$root = $fs->getRootDir();
		$samples = [
			$paths[0],
			$paths[(int) \floor(\count($paths) / 2)],
			$paths[\count($paths) - 1],
			\sprintf('bulk/%03d/f%05d', $dirCount - 1, \min($filesPerDir, $fileCount - ($dirCount - 1) * $filesPerDir) - 1),
		];
		if ($fileCount >= 1000) {
			$samples[] = 'bulk/000/f00999';
		}
		foreach (\array_unique($samples) as $rel) {
			$info = $fs->getInfo($root . '/' . $rel);
			Assert::true($info->isFile(), 'missing after init: ' . $rel);
			Assert::same(0, $info->getSize());
		}

		$payload = 'x';
		$fs->startBuffering();
		foreach ([$paths[0], $paths[\count($paths) - 1]] as $rel) {
			Assert::same(1, $fs->putContent($root . '/' . $rel, $payload));
		}
		$fs->stopBuffering();

		$ro = UfsrFs::fromFile($base, allowWrite: false);
		Assert::same($payload, $ro->getContent($root . '/' . $paths[0]));

		$imageBytes = (int) $fs->diskTotalSpace($root);
		Assert::true($imageBytes > 0, 'image size');

		\fwrite(STDOUT, \sprintf(
			"  initRegistryFiles: files=%d dirs=%d image=%d bytes init=%.2fs\n",
			$fileCount,
			$dirCount,
			$imageBytes,
			$initSeconds,
		));
	});
};
