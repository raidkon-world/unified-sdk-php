<?php
declare(strict_types=1);

namespace raidkon\unified\http;

final class Request
{
	public function __construct(
		private string $url,
		private InitOptions $options = new InitOptions(),
	)  {}

	public function url(): string
	 {}

	public function method(): string
	 {}

	public function headers(): array
	 {}

	public function body(): ?string
	 {}

	public function signal(): ?AbortSignal
	 {}

	public function options(): InitOptions
	 {}
}
