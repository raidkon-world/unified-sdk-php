--TEST--
async\all awaits for all promises
--EXTENSIONS--
raidkon_unified
--FILE--
<?php
use raidkon\unified\async\interfaces\PromiseInterface;
use function raidkon\unified\async\all;

class FakePromise implements PromiseInterface {
    private int $value;
    public function __construct(int $value) { $this->value = $value; }
    public function isPending(): bool { return false; }
    public function isFulfilled(): bool { return true; }
    public function isRejected(): bool { return false; }
    public function data(): int { return $this->value; }
    public function error(): \Throwable { throw new \LogicException('not rejected'); }
}

$result = all([
    'a' => new FakePromise(1),
    'b' => new FakePromise(2),
]);
ksort($result);
echo json_encode($result);
?>
--EXPECT--
{"a":1,"b":2}
