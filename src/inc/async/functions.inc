<?php
declare(strict_types=1);

namespace raidkon\unified\async;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\async\Promise as PolyfillPromise;

if (!\function_exists(__NAMESPACE__ . '\\await')) {
	/**
	 * @template T
	 * @param PromiseInterface<T> $promise
	 * @return T
	 */
	function await(PromiseInterface $promise): mixed
	{
		return \raidkon\unified\polyfill\async\await($promise);
	}
}

if (!\function_exists(__NAMESPACE__ . '\\all')) {
	/**
	 * @template T
	 * @param PromiseInterface<T>[] $promises
	 * @return array<int|string, T>
	 */
	function all(array $promises): array
	{
		return \raidkon\unified\polyfill\async\await(PolyfillPromise::all($promises));
	}
}

if (!\function_exists(__NAMESPACE__ . '\\allSettled')) {
	/**
	 * @template T
	 * @param PromiseInterface<T>[] $promises
	 * @return PromiseSettledResult<T>[]
	 */
	function allSettled(array $promises): array
	{
		return \raidkon\unified\polyfill\async\await(PolyfillPromise::allSettled($promises));
	}
}

if (!\function_exists(__NAMESPACE__ . '\\any')) {
	/**
	 * @template T
	 * @param PromiseInterface<T>[] $promises
	 * @return T
	 */
	function any(array $promises): mixed
	{
		return \raidkon\unified\polyfill\async\await(PolyfillPromise::any($promises));
	}
}

if (!\function_exists(__NAMESPACE__ . '\\race')) {
	/**
	 * @template T
	 * @param PromiseInterface<T>[] $promises
	 * @return T
	 */
	function race(array $promises): mixed
	{
		return \raidkon\unified\polyfill\async\await(PolyfillPromise::race($promises));
	}
}
