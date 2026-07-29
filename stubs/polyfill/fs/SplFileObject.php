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
	)  {}

	public function __destruct()
	 {}

	public function getFileInfo(?string $class_name = null): \SplFileInfo
	 {}

	public function getPathInfo(?string $class_name = null): ?\SplFileInfo
	 {}

	public function openFile(string $mode = 'r', bool $useIncludePath = false, mixed $context = null): \SplFileObject
	 {}

	public function setFlags(int $flags): void
	 {}

	public function getFlags(): int
	 {}

	public function setMaxLineLen(int $max_len): void
	 {}

	public function getMaxLineLen(): int
	 {}

	/** @return array{0: string, 1: string, 2: string} */
	public function getCsvControl(): array
	 {}

	public function setCsvControl(
		string $delimiter = ',',
		string $enclosure = '"',
		string $escape = '\\',
	): void  {}

	public function rewind(): void
	 {}

	public function next(): void
	 {}

	public function valid(): bool
	 {}

	public function key(): int
	 {}

	public function current(): string
	 {}

	public function eof(): bool
	 {}

	public function seek(int $offset): void
	 {}

	public function fgets(): string
	 {}

	public function fgetc(): string|false
	 {}

	public function fread(int $length): string|false
	 {}

	public function fwrite(string $data, int $length = 0): int|false
	 {}

	public function fflush(): bool
	 {}

	public function ftell(): int|false
	 {}

	public function fseek(int $offset, int $whence = \SEEK_SET): int
	 {}

	public function fpassthru(): int
	 {}

	/** @return array<int, string|null>|false */
	public function fgetcsv(
		string $separator = ',',
		string $enclosure = '"',
		string $escape = '\\',
	): array|false  {}

	/** @param list<string|null> $fields */
	public function fputcsv(
		array $fields,
		string $separator = ',',
		string $enclosure = '"',
		string $escape = '\\',
		string $eol = "\n",
	): int|false  {}

	public function getCurrentLine(): string
	 {}

	public function getChildren(): null
	 {}

	public function hasChildren(): false
	 {}

	private function fetchLine(): string|false
	 {}
}
