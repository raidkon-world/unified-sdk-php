--TEST--
Client call roundtrip against local Server
--SKIPIF--
<?php
if (!extension_loaded('raidkon_unified')) {
    die('skip extension not loaded');
}
if (!function_exists('pcntl_fork')) {
    die('skip pcntl required');
}
?>
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
use raidkon\unified\serviceBridge\Client;
use raidkon\unified\serviceBridge\ClientOption;
use raidkon\unified\serviceBridge\Server;
use raidkon\unified\serviceBridge\ServerOption;
use function raidkon\unified\async\timeout;
use function raidkon\unified\polyfill\async\await;

$sock = sys_get_temp_dir() . '/st-phpt-' . getmypid() . '.sock';
@unlink($sock);

$pid = pcntl_fork();
if ($pid === 0) {
    $server = new Server(new ServerOption(socket: $sock));
    $server->onEvent(function ($event) use ($server) {
        if ($event instanceof \raidkon\unified\serviceBridge\EventNewCall) {
            $event->resolve(['ok' => 1]);
            $server->close();
        }
    });
    await($server->loop());
    exit(0);
}

usleep(300000);
$client = new Client(new ClientOption(socket: $sock));
$result = timeout($client->call(['ping' => 1]), 5000)->data();
pcntl_waitpid($pid, $status);
@unlink($sock);
var_export($result);
?>
--EXPECT--
array (
  'ok' => 1,
)
