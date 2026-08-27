<?php
declare(strict_types=1);

namespace raidkon\unified\http;

final readonly class InitOptions
{
	/**
	 * @param array<string, string> $headers
	 */
	public function __construct(
		public string $method = 'GET',
		public array $headers = [],
		public ?string $body = null,
		public ?AbortSignal $signal = null,
	) {
	}
}
