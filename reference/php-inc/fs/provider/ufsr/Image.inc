<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

final class Image
{
	/** @var resource|null */
	private $handle = null;

	public function __construct(
		private readonly string $path,
		private readonly bool $writable,
	) {
		$mode = $writable ? 'c+b' : 'rb';
		$handle = @\fopen($path, $mode);
		if ($handle === false) {
			throw new \RuntimeException('cannot open UFSR image: ' . $path);
		}
		$this->handle = $handle;
	}

	public function path(): string
	{
		return $this->path;
	}

	public function basePath(): string
	{
		return $this->path;
	}

	public function read(int $offset, int $length): string
	{
		if ($length <= 0) {
			return '';
		}
		if (\fseek($this->handle, $offset) !== 0) {
			return '';
		}
		$result = @\fread($this->handle, $length);

		return $result === false ? '' : $result;
	}

	public function write(int $offset, string $bytes): void
	{
		if (!$this->writable) {
			throw new \RuntimeException('image is read-only');
		}
		\fseek($this->handle, $offset);
		$written = \fwrite($this->handle, $bytes);
		if ($written !== \strlen($bytes)) {
			throw new \RuntimeException('short write to UFSR image');
		}
	}

	public function size(): int
	{
		$stat = \fstat($this->handle);
		if ($stat === false) {
			return 0;
		}

		return (int) $stat['size'];
	}

	public function refreshSize(): int
	{
		\clearstatcache(true, $this->path);

		return $this->size();
	}

	public function truncate(int $size): void
	{
		if (!$this->writable) {
			throw new \RuntimeException('image is read-only');
		}
		if (!\ftruncate($this->handle, $size)) {
			throw new \RuntimeException('cannot truncate UFSR image');
		}
	}

	public function sync(): void
	{
		\fflush($this->handle);
		if (\function_exists('fsync')) {
			\fsync($this->handle);
		}
	}

	public function flock(int $operation): bool
	{
		return \flock($this->handle, $operation);
	}

	public function close(): void
	{
		if (!\is_resource($this->handle)) {
			return;
		}
		$handle = $this->handle;
		$this->handle = null;
		\fclose($handle);
	}

	public function __destruct()
	{
		$this->close();
	}
}
