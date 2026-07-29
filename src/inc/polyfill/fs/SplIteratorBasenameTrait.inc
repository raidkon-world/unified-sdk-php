<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

/**
 * Итераторы держат список имён в $entries, а parent::__construct('.') открывает cwd.
 * getBasename() у SplFileInfo читает нативный dir handle — переопределяем через getFilename().
 */
trait SplIteratorBasenameTrait
{
	public function getBasename(string $suffix = ''): string
	{
		$filename = $this->getFilename();
		if ($suffix !== '' && \strlen($filename) >= \strlen($suffix)
			&& \substr($filename, -\strlen($suffix)) === $suffix
		) {
			return \substr($filename, 0, -\strlen($suffix));
		}

		return $filename;
	}
}
