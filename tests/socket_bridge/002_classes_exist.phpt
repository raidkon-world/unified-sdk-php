--TEST--
serviceBridge classes are registered
--EXTENSIONS--
raidkon_unified
--FILE--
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
--EXPECT--
raidkon\unified\serviceBridge\Client:ok
raidkon\unified\serviceBridge\ClientOption:ok
raidkon\unified\serviceBridge\Server:ok
raidkon\unified\serviceBridge\ServerOption:ok
raidkon\unified\polyfill\async\Promise:ok
raidkon\unified\polyfill\async\CallPromise:ok
raidkon\unified\serviceBridge\EventNewMessage:ok
raidkon\unified\serviceBridge\EventNewCall:ok
