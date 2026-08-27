<?php
declare(strict_types=1);

namespace raidkon\unified\http;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\polyfill\http\Transport;

if (!\function_exists(__NAMESPACE__ . '\\fetch')) {
	/**
	 * @return PromiseInterface<Response>
	 */
	function fetch(string|Request $input, ?InitOptions $options = null): PromiseInterface
	{
		if ($input instanceof Request) {
			if ($options !== null) {
				throw new \InvalidArgumentException('options must not be passed when input is Request');
			}
			$request = $input;
		} else {
			$request = new Request($input, $options ?? new InitOptions());
		}

		return Transport::fetch($request);
	}
}
