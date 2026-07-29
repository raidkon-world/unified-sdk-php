<?php
declare(strict_types=1);

namespace raidkon\unified\async;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\async\EventLoop;
use raidkon\unified\polyfill\async\Promise;

/**
* Пауза на ms миллисекунд.
*
* @return PromiseInterface<void>
*/
function sleep(int $ms): PromiseInterface
 {}
