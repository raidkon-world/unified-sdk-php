<?php
$classes = [
    'raidkon\\unified\\serviceBridge\\Client',
    'raidkon\\unified\\serviceBridge\\ClientOption',
    'raidkon\\unified\\serviceBridge\\Server',
    'raidkon\\unified\\serviceBridge\\ServerOption',
    'raidkon\\unified\\polyfill\\async\\Promise',
    'raidkon\\unified\\polyfill\\async\\CallPromise',
    'raidkon\\unified\\serviceBridge\\EventNewMessage',
    'raidkon\\unified\\serviceBridge\\EventNewCall',
];
foreach ($classes as $class) {
    echo $class, ':', class_exists($class) ? 'ok' : 'missing', "\n";
}
?>
