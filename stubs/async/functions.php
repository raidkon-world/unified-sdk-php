<?php
declare(strict_types=1);

namespace raidkon\unified\async;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\async\Promise as PolyfillPromise;

/**
 * @template T
 * @param PromiseInterface<T> $promise
 * @return T
 */
function await(PromiseInterface $promise): mixed
 {}

/**
* @template T
* @param PromiseInterface<T>[] $promises
* @return array<int|string, T>
*/
function all(array $promises): array
 {}

/**
* @template T
* @param PromiseInterface<T>[] $promises
* @return PromiseSettledResult<T>[]
*/
function allSettled(array $promises): array
 {}

/**
* @template T
* @param PromiseInterface<T>[] $promises
* @return T
*/
function any(array $promises): mixed
 {}

/**
* @template T
* @param PromiseInterface<T>[] $promises
* @return T
*/
function race(array $promises): mixed
 {}
