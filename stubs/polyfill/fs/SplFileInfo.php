<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\exceptions\RuntimeException;
use raidkon\unified\fs\OpenOption;
use raidkon\unified\fs\Path;

class SplFileInfo extends \SplFileInfo
{
	use SplPathInfoTrait;

	public function __construct(string $filename)
	 {}

	public function isDot(): bool
	 {}

	public function getFileInfo(?string $class_name = null): SplFileInfo
	 {}

	public function getPathInfo(?string $class_name = null): ?SplFileInfo
	 {}

	public function openFile(string $mode = 'r', bool $useIncludePath = false, mixed $context = null): \SplFileObject
	 {}
}
