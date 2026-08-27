--TEST--
RINIT provides LockOperation from C; legacy bootstrap.inc does not redeclare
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
$extDir = rtrim((string) ini_get('extension_dir'), '/');
$bootstrap = $extDir . '/stream/bootstrap.inc';
if (is_file($bootstrap)) {
    require $bootstrap;
}
echo "OK\n";
?>
--EXPECT--
OK
