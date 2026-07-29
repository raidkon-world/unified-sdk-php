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
	)  {}

	public function status(): int
	 {}

	/** @return array<string, list<string>> */
	public function headers(): array
	 {}

	public function body(): string
	 {}

	public function text(): string
	 {}

	public function json(bool $assoc = true, int $depth = 512, int $flags = 0): mixed
	 {}
}
