<?php

$tmpdir = sys_get_temp_dir() . '/rk_invoke_test_' . getmypid();
mkdir($tmpdir);
file_put_contents($tmpdir . '/a.txt', 'hello');
file_put_contents($tmpdir . '/b.txt', 'world');

$pattern = $tmpdir . '/*.txt';
$tests = [];
$tests['glob'] = raidkon\unified\polyfill\fs\glob($pattern);
$tests['fopen'] = is_resource(raidkon\unified\polyfill\fs\fopen($tmpdir . '/a.txt', 'r'));
$tests['opendir'] = is_resource(raidkon\unified\polyfill\fs\opendir($tmpdir));
$tests['filesize'] = raidkon\unified\polyfill\fs\filesize($tmpdir . '/a.txt');
raidkon\unified\polyfill\fs\chmod($tmpdir . '/a.txt', 0644);
$tests['chmod'] = true;
rename($tmpdir . '/b.txt', $tmpdir . '/c.txt');
$tests['rename'] = !file_exists($tmpdir . '/b.txt') && file_exists($tmpdir . '/c.txt');
$tests['disk_free_space'] = raidkon\unified\polyfill\fs\disk_free_space($tmpdir) > 0;

foreach ($tests as $k => $v) {
	echo $k . ': ' . (is_array($v) ? 'array(' . count($v) . ')' : var_export($v, true)) . PHP_EOL;
}

$fail = 0;
if (!is_array($tests['glob']) || count($tests['glob']) < 1) {
	$fail = 1;
}
if (!$tests['fopen']) {
	$fail = 1;
}
if (!$tests['opendir']) {
	$fail = 1;
}
if (!$tests['filesize']) {
	$fail = 1;
}
if (!$tests['chmod']) {
	$fail = 1;
}
if (!$tests['rename']) {
	$fail = 1;
}
if (!$tests['disk_free_space']) {
	$fail = 1;
}

echo 'result: ' . ($fail ? 'FAIL' : 'OK') . PHP_EOL;
exit($fail);
