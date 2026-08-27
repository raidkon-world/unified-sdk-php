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
	{
		$this->path = spl_path($filename);
		parent::__construct($this->path);
	}

	public function isDot(): bool
	{
		$name = $this->getFilename();

		return $name === '.' || $name === '..';
	}

	public function getFileInfo(?string $class_name = null): SplFileInfo
	{
		$info = parent::getFileInfo($class_name);

		return $info instanceof self ? $info : new self(spl_path($info->getPathname()));
	}

	public function getPathInfo(?string $class_name = null): ?SplFileInfo
	{
		$info = parent::getPathInfo($class_name);
		if ($info === null) {
			return null;
		}

		return $info instanceof self ? $info : new self(spl_path($info->getPathname()));
	}

	public function openFile(string $mode = 'r', bool $useIncludePath = false, mixed $context = null): \SplFileObject
	{
		return new SplFileObject($this->path, $mode, $useIncludePath, $context);
	}
}
