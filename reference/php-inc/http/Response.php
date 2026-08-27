<?php
declare(strict_types=1);

namespace raidkon\unified\http;

final class Response
{
	/**
	 * @param array<string, list<string>> $headers
	 */
	public function __construct(
		private int $status,
		private array $headers,
		private string $body,
	) {
	}

	public function status(): int
	{
		return $this->status;
	}

	/** @return array<string, list<string>> */
	public function headers(): array
	{
		return $this->headers;
	}

	public function body(): string
	{
		return $this->body;
	}

	public function text(): string
	{
		return $this->body;
	}

	public function json(bool $assoc = true, int $depth = 512, int $flags = 0): mixed
	{
		return \json_decode($this->body, $assoc, $depth, JSON_THROW_ON_ERROR | $flags);
	}
}
