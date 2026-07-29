<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\async;

use raidkon\unified\async\interfaces\PromiseInterface;

/**
 * Ожидание settle promise в fiber-runtime или блокирующий poll в sync-контексте.
 *
 * @template T
 * @param PromiseInterface<T> $promise
 * @return T
 */
function await(PromiseInterface $promise): mixed
 {}
