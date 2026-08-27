--TEST--
RINIT bootstrap declares symbols from extension_dir or C MINIT, not /tmp/raidkon_unified_boot_*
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
if (is_string($file) && str_contains($file, '/tmp/raidkon_unified_boot')) {
    echo "bad: tmp path\n";
    exit(1);
}
echo "ok\n";
?>
--EXPECT--
ok
