--TEST--
polyfill stream bootstrap after RINIT does not redeclare StreamType
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
$enum = 'raidkon\unified\polyfill\stream\enums\StreamType';
$extDir = rtrim((string) ini_get('extension_dir'), '/');
$bootstrap = $extDir . '/polyfill/stream/bootstrap.inc';
if (!is_file($bootstrap)) {
    $path = $extDir . '/stream/bootstrap.inc';
    if (!is_file($path)) {
        echo "skip: no stream bootstrap\n";
        exit(0);
    }
    require $path;
} else {
    require $bootstrap;
}
echo "OK\n";
?>
--EXPECT--
OK
