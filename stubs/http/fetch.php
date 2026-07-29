<?php
declare(strict_types=1);

namespace raidkon\unified\http;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\http\Transport;

/**
* @return PromiseInterface<Response>
*/
function fetch(string|Request $input, ?InitOptions $options = null): PromiseInterface
 {}
