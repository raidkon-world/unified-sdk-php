<?php
declare(strict_types=1);

require __DIR__ . '/bootstrap.php';

use raidkon\unified\fs\RegistryFiles;
use raidkon\unified\fs\provider\ufsr\UfsrFs;

$dir = \sys_get_temp_dir() . '/ufsr-smoke-' . \getmypid();
\mkdir($dir, 0777, true);
$base = $dir . '/app.ufsr';

$fs = UfsrFs::fromFile($base, allowWrite: true);
$registry = new RegistryFiles();
$registry->addDir('', 0, 0, 0755);
$registry->addDir('vendor', 0, 0, 0755);
$registry->addFile('vendor/foo.php', 0, 0, 0644, 11);
$fs->initRegistryFiles($registry);
$fs->startBuffering();
$written = $fs->putContent($fs->getRootDir() . '/vendor/foo.php', '<?php echo 1;');
$fs->stopBuffering();
echo "written=$written\n";
echo 'content=' . $fs->getContent($fs->getRootDir() . '/vendor/foo.php') . "\n";
$ro = UfsrFs::fromFile($base, allowWrite: false);
echo 'after reopen=' . $ro->getContent($ro->getRootDir() . '/vendor/foo.php') . "\n";
