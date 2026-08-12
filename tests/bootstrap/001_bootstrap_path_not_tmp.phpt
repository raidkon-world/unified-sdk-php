--TEST--
RINIT bootstrap declares symbols from extension_dir, not /tmp/raidkon_unified_boot_*
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
$enum = 'raidkon\unified\stream\enums\LockOperation';
if (!enum_exists($enum, false)) {
    echo "missing enum\n";
    exit(1);
}
$file = (new ReflectionEnum($enum))->getFileName();
if (str_contains($file, '/tmp/raidkon_unified_boot')) {
    echo "bad: tmp path\n";
    exit(1);
}
if (!str_contains($file, 'stream/enums/LockOperation.inc')) {
    echo "bad: unexpected path {$file}\n";
    exit(1);
}
echo "ok\n";
?>
--EXPECT--
ok
