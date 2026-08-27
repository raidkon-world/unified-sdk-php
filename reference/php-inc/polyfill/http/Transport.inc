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
	{
		$signal = $request->signal();
		if ($signal?->isAborted()) {
			return Promise::deferred(static function (callable $resolve, callable $reject): void {
				$reject(new \RuntimeException('fetch aborted'));
			});
		}

		if (\function_exists('curl_multi_init')) {
			return self::fetchCurl($request);
		}

		return self::fetchStream($request);
	}

	private static function fetchCurl(Request $request): PromiseInterface
	{
		return Promise::deferred(static function (callable $resolve, callable $reject) use ($request): void {
			self::ensureCurlMulti();

			$easy = \curl_init($request->url());
			if ($easy === false) {
				$reject(new \RuntimeException('curl_init failed'));

				return;
			}

			$method = $request->method();
			\curl_setopt_array($easy, [
				CURLOPT_RETURNTRANSFER => true,
				CURLOPT_HEADER => true,
				CURLOPT_CUSTOMREQUEST => $method,
				CURLOPT_FOLLOWLOCATION => true,
				CURLOPT_MAXREDIRS => 5,
			]);

			$headerLines = [];
			foreach ($request->headers() as $name => $value) {
				$headerLines[] = $name . ': ' . $value;
			}
			if ($headerLines !== []) {
				\curl_setopt($easy, CURLOPT_HTTPHEADER, $headerLines);
			}

			$body = $request->body();
			if ($body !== null && $method !== 'GET' && $method !== 'HEAD') {
				\curl_setopt($easy, CURLOPT_POSTFIELDS, $body);
			}

			$id = \spl_object_id($easy);
			$signal = $request->signal();
			self::$curlPending[$id] = [
				'easy' => $easy,
				'resolve' => $resolve,
				'reject' => $reject,
				'signal' => $signal,
			];

			if ($signal !== null) {
				$signal->onAbort(static function () use ($id, $easy): void {
					self::abortCurl($id, $easy);
				});
			}

			\curl_multi_add_handle(self::$curlMulti, $easy);
			self::registerPoller();
		});
	}

	private static function fetchStream(Request $request): PromiseInterface
	{
		return Promise::deferred(static function (callable $resolve, callable $reject) use ($request): void {
			try {
				$streamRequest = StreamRequest::start($request);
			} catch (\Throwable $e) {
				$reject($e);

				return;
			}

			$streamRequest->onComplete = static function (Response $response) use ($resolve): void {
				$resolve($response);
			};
			$streamRequest->onError = static function (\Throwable $e) use ($reject): void {
				$reject($e);
			};

			$signal = $request->signal();
			if ($signal !== null) {
				$signal->onAbort(static function () use ($streamRequest): void {
					$streamRequest->abort();
				});
			}

			self::$streamPending[] = $streamRequest;
			self::registerPoller();
		});
	}

	private static function ensureCurlMulti(): void
	{
		if (self::$curlMulti === null) {
			self::$curlMulti = \curl_multi_init();
		}
	}

	private static function abortCurl(int $id, \CurlHandle $easy): void
	{
		$pending = self::$curlPending[$id] ?? null;
		if ($pending === null) {
			return;
		}

		if (self::$curlMulti !== null) {
			\curl_multi_remove_handle(self::$curlMulti, $easy);
		}
		\curl_close($easy);
		unset(self::$curlPending[$id]);
		($pending['reject'])(new \RuntimeException('fetch aborted'));
		self::maybeUnregisterPoller();
	}

	public static function poll(): void
	{
		if (self::$curlMulti !== null && self::$curlPending !== []) {
			self::pollCurl();
		}

		if (self::$streamPending !== []) {
			self::pollStreams();
		}

		self::maybeUnregisterPoller();
	}

	private static function pollCurl(): void
	{
		do {
			$status = \curl_multi_exec(self::$curlMulti, $running);
		} while ($status === CURLM_CALL_MULTI_PERFORM);

		while ($info = \curl_multi_info_read(self::$curlMulti)) {
			$easy = $info['handle'];
			$id = \spl_object_id($easy);
			$pending = self::$curlPending[$id] ?? null;
			if ($pending === null) {
				continue;
			}

			\curl_multi_remove_handle(self::$curlMulti, $easy);

			if ($info['msg'] !== CURLMSG_DONE || $info['result'] !== CURLE_OK) {
				$err = \curl_error($easy);
				\curl_close($easy);
				unset(self::$curlPending[$id]);
				($pending['reject'])(new \RuntimeException($err !== '' ? $err : 'curl request failed'));

				continue;
			}

			$raw = (string) \curl_multi_getcontent($easy);
			$statusCode = (int) \curl_getinfo($easy, CURLINFO_RESPONSE_CODE);
			$headerSize = (int) \curl_getinfo($easy, CURLINFO_HEADER_SIZE);
			\curl_close($easy);
			unset(self::$curlPending[$id]);

			$headerRaw = \substr($raw, 0, $headerSize);
			$body = \substr($raw, $headerSize);
			($pending['resolve'])(self::parseResponse($statusCode, $headerRaw, $body));
		}

		if ($running > 0) {
			\curl_multi_select(self::$curlMulti, 0.01);
		}
	}

	private static function pollStreams(): void
	{
		$read = [];
		$write = [];
		$except = [];

		foreach (self::$streamPending as $index => $streamRequest) {
			if ($streamRequest->isDone()) {
				unset(self::$streamPending[$index]);
				continue;
			}

			$streamRequest->collectSelect($read, $write);
		}

		self::$streamPending = \array_values(self::$streamPending);

		if ($read === [] && $write === []) {
			return;
		}

		$sec = 0;
		$usec = 10_000;
		\stream_select($read, $write, $except, $sec, $usec);

		foreach (self::$streamPending as $index => $streamRequest) {
			if ($streamRequest->isDone()) {
				unset(self::$streamPending[$index]);
				continue;
			}

			$streamRequest->tick($read, $write);
		}

		self::$streamPending = \array_values(self::$streamPending);
	}

	private static function parseResponse(int $status, string $headerRaw, string $body): Response
	{
		/** @var array<string, list<string>> $headers */
		$headers = [];
		foreach (\preg_split("/\r\n|\n|\r/", $headerRaw) ?: [] as $line) {
			if ($line === '' || \str_contains($line, 'HTTP/')) {
				continue;
			}
			$parts = \explode(':', $line, 2);
			if (\count($parts) !== 2) {
				continue;
			}
			$name = \strtolower(\trim($parts[0]));
			$value = \trim($parts[1]);
			$headers[$name][] = $value;
		}

		return new Response($status, $headers, $body);
	}

	private static function registerPoller(): void
	{
		if (self::$pollerRegistered) {
			return;
		}

		self::$pollerRegistered = true;
		self::$poller = static function (): void {
			self::poll();
		};
		EventLoop::registerPoller(self::$poller);
	}

	private static function maybeUnregisterPoller(): void
	{
		if (!self::$pollerRegistered) {
			return;
		}

		if (self::$curlPending !== [] || self::$streamPending !== []) {
			return;
		}

		if (self::$poller !== null) {
			EventLoop::unregisterPoller(self::$poller);
		}

		self::$pollerRegistered = false;
		self::$poller = null;
	}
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
	) {
	}

	public static function start(Request $request): self
	{
		$parts = \parse_url($request->url());
		if ($parts === false || !isset($parts['host'])) {
			throw new \InvalidArgumentException('invalid url: ' . $request->url());
		}

		$scheme = $parts['scheme'] ?? 'http';
		$tls = $scheme === 'https';
		$port = isset($parts['port']) ? (int) $parts['port'] : ($tls ? 443 : 80);
		$path = ($parts['path'] ?? '/') . (isset($parts['query']) ? '?' . $parts['query'] : '');

		$self = new self($request, $parts['host'], $port, $path, $tls);
		$self->connect();

		return $self;
	}

	private function connect(): void
	{
		$target = ($this->tls ? 'ssl://' : 'tcp://') . $this->host . ':' . $this->port;
		$context = \stream_context_create([
			'ssl' => [
				'SNI_enabled' => true,
				'peer_name' => $this->host,
			],
		]);

		$socket = @\stream_socket_client(
			$target,
			$errno,
			$errstr,
			0,
			STREAM_CLIENT_CONNECT | STREAM_CLIENT_ASYNC_CONNECT,
			$context,
		);

		if ($socket === false) {
			throw new \RuntimeException('connect failed: ' . $errstr . ' (' . $errno . ')');
		}

		\stream_set_blocking($socket, false);
		$this->socket = $socket;
		$this->requestBytes = $this->buildRequest();
	}

	private function buildRequest(): string
	{
		$method = $this->request->method();
		$body = $this->request->body() ?? '';
		$lines = [
			$method . ' ' . $this->path . ' HTTP/1.1',
			'Host: ' . $this->host,
			'Connection: close',
			'Accept: */*',
		];

		foreach ($this->request->headers() as $name => $value) {
			$lines[] = $name . ': ' . $value;
		}

		if ($body !== '' && !self::hasHeader($this->request->headers(), 'content-length')) {
			$lines[] = 'Content-Length: ' . \strlen($body);
		}

		$lines[] = '';
		$lines[] = $body;

		return \implode("\r\n", $lines);
	}

	/** @param array<string, string> $headers */
	private static function hasHeader(array $headers, string $name): bool
	{
		$needle = \strtolower($name);
		foreach ($headers as $key => $_) {
			if (\strtolower($key) === $needle) {
				return true;
			}
		}

		return false;
	}

	public function isDone(): bool
	{
		return $this->done;
	}

	public function abort(): void
	{
		if ($this->done) {
			return;
		}

		$this->finishError(new \RuntimeException('fetch aborted'));
	}

	/** @param list<resource> $read @param list<resource> $write */
	public function collectSelect(array &$read, array &$write): void
	{
		if ($this->socket === null || $this->done) {
			return;
		}

		if ($this->state === self::STATE_CONNECT) {
			$write[] = $this->socket;
		} elseif ($this->state === self::STATE_SEND) {
			$write[] = $this->socket;
		} else {
			$read[] = $this->socket;
		}
	}

	/** @param list<resource> $read @param list<resource> $write */
	public function tick(array $read, array $write): void
	{
		if ($this->socket === null || $this->done) {
			return;
		}

		if ($this->state === self::STATE_CONNECT) {
			if (\in_array($this->socket, $write, true) || @\fwrite($this->socket, '') !== false) {
				$this->state = self::STATE_SEND;
			}

			return;
		}

		if ($this->state === self::STATE_SEND) {
			$written = @\fwrite($this->socket, $this->requestBytes);
			if ($written === false) {
				$this->finishError(new \RuntimeException('failed to send request'));

				return;
			}
			if ($written > 0) {
				$this->requestBytes = \substr($this->requestBytes, $written);
			}
			if ($this->requestBytes === '') {
				$this->state = self::STATE_READ;
			}

			return;
		}

		$chunk = @\fread($this->socket, 8192);
		if ($chunk === false) {
			$this->finishError(new \RuntimeException('failed to read response'));

			return;
		}
		if ($chunk === '') {
			if (\feof($this->socket)) {
				$this->finishSuccess();
			}

			return;
		}

		$this->responseBuffer .= $chunk;
	}

	private function finishSuccess(): void
	{
		if ($this->done) {
			return;
		}

		$this->done = true;
		$this->closeSocket();

		[$status, $headers, $body] = self::parseHttpMessage($this->responseBuffer);
		$onComplete = $this->onComplete;
		if ($onComplete !== null) {
			$onComplete(new Response($status, $headers, $body));
		}
	}

	private function finishError(\Throwable $e): void
	{
		if ($this->done) {
			return;
		}

		$this->done = true;
		$this->closeSocket();
		$onError = $this->onError;
		if ($onError !== null) {
			$onError($e);
		}
	}

	private function closeSocket(): void
	{
		if (\is_resource($this->socket)) {
			\fclose($this->socket);
		}
		$this->socket = null;
	}

	/** @return array{0: int, 1: array<string, list<string>>, 2: string} */
	private static function parseHttpMessage(string $raw): array
	{
		$pos = \strpos($raw, "\r\n\r\n");
		if ($pos === false) {
			throw new \RuntimeException('malformed HTTP response');
		}

		$head = \substr($raw, 0, $pos);
		$body = \substr($raw, $pos + 4);
		$lines = \preg_split("/\r\n/", $head) ?: [];
		$status = 0;
		if (isset($lines[0]) && \preg_match('/HTTP\/\d(?:\.\d)?\s+(\d+)/', $lines[0], $m)) {
			$status = (int) $m[1];
		}

		/** @var array<string, list<string>> $headers */
		$headers = [];
		for ($i = 1, $n = \count($lines); $i < $n; $i++) {
			$parts = \explode(':', $lines[$i], 2);
			if (\count($parts) !== 2) {
				continue;
			}
			$name = \strtolower(\trim($parts[0]));
			$headers[$name][] = \trim($parts[1]);
		}

		if (isset($headers['transfer-encoding']) && \in_array('chunked', $headers['transfer-encoding'], true)) {
			$body = self::decodeChunked($body);
		}

		return [$status, $headers, $body];
	}

	private static function decodeChunked(string $body): string
	{
		$out = '';
		$offset = 0;
		$len = \strlen($body);
		while ($offset < $len) {
			$lineEnd = \strpos($body, "\r\n", $offset);
			if ($lineEnd === false) {
				break;
			}
			$sizeHex = \trim(\substr($body, $offset, $lineEnd - $offset));
			$size = (int) \hexdec($sizeHex);
			$offset = $lineEnd + 2;
			if ($size === 0) {
				break;
			}
			$out .= \substr($body, $offset, $size);
			$offset += $size + 2;
		}

		return $out;
	}
}
