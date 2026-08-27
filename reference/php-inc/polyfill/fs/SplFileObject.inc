<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\exceptions\RuntimeException;
use raidkon\unified\fs\OpenOption;
use raidkon\unified\fs\Path;

use function raidkon\unified\polyfill\stream\toResource;

class SplFileObject extends \SplFileObject
{
	use SplPathInfoTrait;

	private mixed $handle;

	private string $mode;

	private int $objectFlags = self::DROP_NEW_LINE;

	private int $maxLineLen = 0;

	private string $csvDelimiter = ',';

	private string $csvEnclosure = '"';

	private string $csvEscape = '\\';

	private int $iteratorKey = 0;

	private string|false $iteratorLine = false;

	public function __construct(
		string $filename,
		string $mode = 'r',
		bool $useIncludePath = false,
		mixed $context = null,
	) {
		$this->path = spl_path($filename);
		$this->mode = $mode;

		$handle = Path::of($this->path)->entity()->open($mode, new OpenOption(
			useIncludePath: $useIncludePath,
			context: $context,
		));
		if ($handle === null) {
			throw new RuntimeException('Cannot open file: ' . $filename);
		}

		$this->handle = toResource($handle);

		parent::__construct('php://memory', 'r');
	}

	public function __destruct()
	{
		if (\is_resource($this->handle)) {
			fclose($this->handle);
		}
	}

	public function getFileInfo(?string $class_name = null): \SplFileInfo
	{
		return new SplFileInfo($this->path);
	}

	public function getPathInfo(?string $class_name = null): ?\SplFileInfo
	{
		$dir = Path::of($this->path)->getInfo()->getDirname(1) ?? '.';
		return new SplFileInfo($dir);
	}

	public function openFile(string $mode = 'r', bool $useIncludePath = false, mixed $context = null): \SplFileObject
	{
		return new SplFileObject($this->path, $mode, $useIncludePath, $context);
	}

	public function setFlags(int $flags): void
	{
		$this->objectFlags = $flags;
	}

	public function getFlags(): int
	{
		return $this->objectFlags;
	}

	public function setMaxLineLen(int $max_len): void
	{
		$this->maxLineLen = $max_len;
	}

	public function getMaxLineLen(): int
	{
		return $this->maxLineLen;
	}

	/** @return array{0: string, 1: string, 2: string} */
	public function getCsvControl(): array
	{
		return [$this->csvDelimiter, $this->csvEnclosure, $this->csvEscape];
	}

	public function setCsvControl(
		string $delimiter = ',',
		string $enclosure = '"',
		string $escape = '\\',
	): void {
		$this->csvDelimiter = $delimiter;
		$this->csvEnclosure = $enclosure;
		$this->csvEscape = $escape;
	}

	public function rewind(): void
	{
		fseek($this->handle, 0);
		$this->iteratorKey = 0;
		$this->iteratorLine = false;
	}

	public function next(): void
	{
		$this->iteratorLine = $this->fetchLine();
		if ($this->iteratorLine !== false) {
			$this->iteratorKey++;
		}
	}

	public function valid(): bool
	{
		return $this->iteratorLine !== false || !$this->eof();
	}

	public function key(): int
	{
		return $this->iteratorKey;
	}

	public function current(): string
	{
		if ($this->iteratorLine === false && !$this->eof()) {
			$this->iteratorLine = $this->fetchLine();
		}

		return $this->iteratorLine === false ? '' : $this->iteratorLine;
	}

	public function eof(): bool
	{
		return feof($this->handle);
	}

	public function seek(int $offset): void
	{
		fseek($this->handle, $offset);
	}

	public function fgets(): string
	{
		$line = $this->fetchLine();

		return $line === false ? '' : $line;
	}

	public function fgetc(): string|false
	{
		return fgetc($this->handle);
	}

	public function fread(int $length): string|false
	{
		return fread($this->handle, $length);
	}

	public function fwrite(string $data, int $length = 0): int|false
	{
		return fwrite($this->handle, $data, $length);
	}

	public function fflush(): bool
	{
		return fflush($this->handle);
	}

	public function ftell(): int|false
	{
		return ftell($this->handle);
	}

	public function fseek(int $offset, int $whence = \SEEK_SET): int
	{
		return fseek($this->handle, $offset, $whence);
	}

	public function fpassthru(): int
	{
		return fpassthru($this->handle);
	}

	/** @return array<int, string|null>|false */
	public function fgetcsv(
		string $separator = ',',
		string $enclosure = '"',
		string $escape = '\\',
	): array|false {
		return fgetcsv($this->handle, $separator, $enclosure, $escape);
	}

	/** @param list<string|null> $fields */
	public function fputcsv(
		array $fields,
		string $separator = ',',
		string $enclosure = '"',
		string $escape = '\\',
		string $eol = "\n",
	): int|false {
		return fputcsv($this->handle, $fields, $separator, $enclosure, $escape, $eol);
	}

	public function getCurrentLine(): string
	{
		return $this->iteratorLine === false ? '' : $this->iteratorLine;
	}

	public function getChildren(): null
	{
		throw new \LogicException('An SplFileObject cannot have children');
	}

	public function hasChildren(): false
	{
		return false;
	}

	private function fetchLine(): string|false
	{
		$length = $this->maxLineLen > 0 ? $this->maxLineLen : null;
		$line = fgets($this->handle, $length);
		if ($line === false) {
			return false;
		}

		if (($this->objectFlags & self::DROP_NEW_LINE) !== 0) {
			$line = \rtrim($line, "\r\n");
		}

		return $line;
	}
}
