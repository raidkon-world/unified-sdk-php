<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\FinderOptionInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathMode;

/**
 * Опции поиска по паттерну (glob-флаги и параметры обхода).
 * Маппинг на нативный glob — внутри реализации / C-слоя.
 */
final class FinderOption implements FinderOptionInterface
{
	public function __construct(
		public bool $markDirectories = false,
		public bool $sortResults = true,
		public bool $matchLiteralWhenNoWildcards = true,
		public bool $noBackslashEscape = false,
		public bool $onlyDirectories = false,
		public bool $stopOnReadError = false,
		public bool $expandBraces = false,
		private ?PathInterface $root = null,
		private ?PathInterface $base = null,
		private PathMode $readMode = PathMode::Lazy,
		private bool $skipDotDirs = true,
		private ?\Closure $filter = null,
	) {
	}

	public function isMarkDirectories(): bool
	{
		return $this->markDirectories;
	}

	public function isSortResults(): bool
	{
		return $this->sortResults;
	}

	public function isMatchLiteralWhenNoWildcards(): bool
	{
		return $this->matchLiteralWhenNoWildcards;
	}

	public function isNoBackslashEscape(): bool
	{
		return $this->noBackslashEscape;
	}

	public function isOnlyDirectories(): bool
	{
		return $this->onlyDirectories;
	}

	public function isStopOnReadError(): bool
	{
		return $this->stopOnReadError;
	}

	public function isExpandBraces(): bool
	{
		return $this->expandBraces;
	}

	/**
	 * Корень обхода: искать только внутри этого каталога (и поддерева).
	 * null — без ограничения (весь unified FS, как задано паттерном и base).
	 */
	public function getRoot(): ?PathInterface
	{
		return $this->root;
	}

	public function setRoot(?PathInterface $path): static
	{
		$this->root = $path;

		return $this;
	}

	/**
	 * База для относительного паттерна (аналог cwd для glob); если null — unified cwd.
	 */
	public function getBase(): ?PathInterface
	{
		return $this->base;
	}

	public function setBase(?PathInterface $path): static
	{
		$this->base = $path;

		return $this;
	}

	public function getReadMode(): PathMode
	{
		return $this->readMode;
	}

	public function setReadMode(PathMode $mode): static
	{
		$this->readMode = $mode;

		return $this;
	}

	/** Пропускать `.` и `..` при listing / обходе дерева. По умолчанию true. */
	public function isSkipDotDirs(): bool
	{
		return $this->skipDotDirs;
	}

	public function setSkipDotDirs(bool $skip = true): static
	{
		$this->skipDotDirs = $skip;

		return $this;
	}

	/**
	 * @param \Closure(EntityInterface): bool $callback
	 */
	public function setFilterCallback(\Closure $callback): static
	{
		$this->filter = $callback;

		return $this;
	}

	public function hasFilterCallback(): bool
	{
		return $this->filter !== null;
	}

	public function clearFilterCallback(): static
	{
		$this->filter = null;

		return $this;
	}

	/** @return \Closure(EntityInterface): bool|null */
	public function getFilterCallback(): ?\Closure
	{
		return $this->filter;
	}
}
