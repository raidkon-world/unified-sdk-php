<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\http;

use raidkon\unified\async\interfaces\PromiseInterface;
use raidkon\unified\http\AbortSignal;
use raidkon\unified\http\Request;
use raidkon\unified\http\Response;
use raidkon\unified\polyfill\async\EventLoop;
use raidkon\unified\polyfill\async\Promise;

/**
 * Асинхронный HTTP-транспорт: curl_multi при наличии ext-curl, иначе stream_select.
 *
 * TODO(v2): нативный C-слой на libcurl_multi с прямой привязкой к polyfill Promise.
 * TODO(v2): file://, редиректы, таймауты, полная поддержка AbortSignal mid-flight.
 */
final class Transport
{
	private static bool $pollerRegistered = false;

	/** @var (\Closure(): void)|null */
	private static ?\Closure $poller = null;

	/** @var \CurlMultiHandle|null */
	private static mixed $curlMulti = null;

	/** @var array<int, array{easy: \CurlHandle, resolve: callable, reject: callable, signal: ?AbortSignal}> */
	private static array $curlPending = [];

	/** @var list<StreamRequest> */
	private static array $streamPending = [];

	public static function fetch(Request $request): PromiseInterface
	 {}

	private static function fetchCurl(Request $request): PromiseInterface
	 {}

	private static function fetchStream(Request $request): PromiseInterface
	 {}

	private static function ensureCurlMulti(): void
	 {}

	private static function abortCurl(int $id, \CurlHandle $easy): void
	 {}

	public static function poll(): void
	 {}

	private static function pollCurl(): void
	 {}

	private static function pollStreams(): void
	 {}

	private static function parseResponse(int $status, string $headerRaw, string $body): Response
	 {}

	private static function registerPoller(): void
	 {}

	private static function maybeUnregisterPoller(): void
	 {}
}

/**
 * @internal
 */
final class StreamRequest
{
	private const STATE_CONNECT = 'connect';
	private const STATE_SEND = 'send';
	private const STATE_READ = 'read';
	private const STATE_DONE = 'done';

	/** @var resource|null */
	private mixed $socket = null;

	private string $state = self::STATE_CONNECT;

	private string $requestBytes = '';

	private string $responseBuffer = '';

	private bool $done = false;

	/** @var callable(Response): void|null */
	public $onComplete;

	/** @var callable(\Throwable): void|null */
	public $onError;

	private function __construct(
		private readonly Request $request,
		private readonly string $host,
		private readonly int $port,
		private readonly string $path,
		private readonly bool $tls,
	)  {}

	public static function start(Request $request): self
	 {}

	private function connect(): void
	 {}

	private function buildRequest(): string
	 {}

	/** @param array<string, string> $headers */
	private static function hasHeader(array $headers, string $name): bool
	 {}

	public function isDone(): bool
	 {}

	public function abort(): void
	 {}

	/** @param list<resource> $read @param list<resource> $write */
	public function collectSelect(array &$read, array &$write): void
	 {}

	/** @param list<resource> $read @param list<resource> $write */
	public function tick(array $read, array $write): void
	 {}

	private function finishSuccess(): void
	 {}

	private function finishError(\Throwable $e): void
	 {}

	private function closeSocket(): void
	 {}

	/** @return array{0: int, 1: array<string, list<string>>, 2: string} */
	private static function parseHttpMessage(string $raw): array
	 {}

	private static function decodeChunked(string $body): string
	 {}
}
