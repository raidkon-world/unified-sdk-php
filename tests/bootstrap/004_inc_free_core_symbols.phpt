--TEST--
C-only RINIT: core symbols from C MINIT without reference/php-inc in extension_dir
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
$checks = [
    ['interface', 'raidkon\\unified\\fs\\interfaces\\FsInterface'],
    ['enum', 'raidkon\\unified\\stream\\enums\\LockOperation'],
    ['class', 'raidkon\\unified\\polyfill\\async\\Promise'],
    ['class', 'raidkon\\unified\\fs\\Path'],
];
foreach ($checks as [$kind, $name]) {
    $exists = match ($kind) {
        'interface' => interface_exists($name, false),
        'enum' => enum_exists($name, false),
        default => class_exists($name, false),
    };
    if (!$exists) {
        echo "missing {$name}\n";
        exit(1);
    }
}
echo "ok\n";
?>
--EXPECT--
ok
