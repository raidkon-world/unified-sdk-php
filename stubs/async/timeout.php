<?php
declare(strict_types=1);

namespace raidkon\unified\async;

use raidkon\unified\async\exceptions\TimeoutException;
use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\async\Promise;

/**
* @template T
* @param PromiseInterface<T> $promise
* @return PromiseInterface<T>
*/
function timeout(PromiseInterface $promise, ?int $timeoutMs = null): PromiseInterface
 {}
