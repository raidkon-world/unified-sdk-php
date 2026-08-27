--TEST--
RINIT provides StreamType from C; legacy stream bootstrap does not redeclare
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
$enum = 'raidkon\unified\polyfill\stream\enums\StreamType';
if (!enum_exists($enum, false)) {
    echo "missing StreamType\n";
    exit(1);
}
$file = (new ReflectionEnum($enum))->getFileName();
if (is_string($file) && str_contains($file, '/tmp/raidkon_unified_boot')) {
    echo "bad: tmp path\n";
    exit(1);
}
$extDir = rtrim((string) ini_get('extension_dir'), '/');
foreach (['polyfill/stream/bootstrap.inc', 'stream/bootstrap.inc'] as $rel) {
    $path = $extDir . '/' . $rel;
    if (is_file($path)) {
        require $path;
        break;
    }
}
echo "OK\n";
?>
--EXPECT--
OK
