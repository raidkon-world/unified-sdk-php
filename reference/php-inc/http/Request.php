<?php
declare(strict_types=1);

namespace raidkon\unified\http;

final class Request
{
	public function __construct(
		private string $url,
		private InitOptions $options = new InitOptions(),
	) {
		if ($url === '') {
			throw new \InvalidArgumentException('Request url must not be empty');
		}
	}

	public function url(): string
	{
		return $this->url;
	}

	public function method(): string
	{
		return \strtoupper($this->options->method);
	}

	public function headers(): array
	{
		return $this->options->headers;
	}

	public function body(): ?string
	{
		return $this->options->body;
	}

	public function signal(): ?AbortSignal
	{
		return $this->options->signal;
	}

	public function options(): InitOptions
	{
		return $this->options;
	}
}
