--TEST--
stream/bootstrap.inc after RINIT does not redeclare LockOperation
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
$enum = 'raidkon\unified\stream\enums\LockOperation';
$extDir = rtrim((string) ini_get('extension_dir'), '/');
$bootstrap = $extDir . '/stream/bootstrap.inc';
if (!is_file($bootstrap)) {
    echo "skip: no bootstrap at {$bootstrap}\n";
    exit(0);
}
require $bootstrap;
echo "OK\n";
?>
--EXPECT--
OK
