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
	)  {}

	public function isMarkDirectories(): bool
	 {}

	public function isSortResults(): bool
	 {}

	public function isMatchLiteralWhenNoWildcards(): bool
	 {}

	public function isNoBackslashEscape(): bool
	 {}

	public function isOnlyDirectories(): bool
	 {}

	public function isStopOnReadError(): bool
	 {}

	public function isExpandBraces(): bool
	 {}

	/**
	 * Корень обхода: искать только внутри этого каталога (и поддерева).
	 * null — без ограничения (весь unified FS, как задано паттерном и base).
	 */
	public function getRoot(): ?PathInterface
	 {}

	public function setRoot(?PathInterface $path): static
	 {}

	/**
	 * База для относительного паттерна (аналог cwd для glob); если null — unified cwd.
	 */
	public function getBase(): ?PathInterface
	 {}

	public function setBase(?PathInterface $path): static
	 {}

	public function getReadMode(): PathMode
	 {}

	public function setReadMode(PathMode $mode): static
	 {}

	/** Пропускать `.` и `..` при listing / обходе дерева. По умолчанию true. */
	public function isSkipDotDirs(): bool
	 {}

	public function setSkipDotDirs(bool $skip = true): static
	 {}

	/**
	 * @param \Closure(EntityInterface): bool $callback
	 */
	public function setFilterCallback(\Closure $callback): static
	 {}

	public function hasFilterCallback(): bool
	 {}

	public function clearFilterCallback(): static
	 {}

	/** @return \Closure(EntityInterface): bool|null */
	public function getFilterCallback(): ?\Closure
	 {}
}
