<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\async;

use raidkon\unified\async\interfaces\CallPromiseInterface;

/**
 * Wire call promise: extends polyfill Promise with cancel().
 *
 * @template T
 * @extends Promise<T>
 * @implements CallPromiseInterface<T>
 */
class CallPromise extends Promise implements CallPromiseInterface
{
	public function cancel(): void
	{
		if (\function_exists('__st_call_promise_cancel')) {
			\__st_call_promise_cancel($this);
		}
	}
}
