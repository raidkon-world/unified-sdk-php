<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\iterators\FilteredIterator;
use raidkon\unified\fs\iterators\EntitiesIterator;
use raidkon\unified\fs\FinderOption;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\FinderInterface;
use raidkon\unified\fs\interfaces\FinderOptionInterface;
use raidkon\unified\fs\IteratorOption;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;

final class Finder implements FinderInterface
{
	private string $pattern = '*';

	public function __construct(
		private FinderOptionInterface $options = new FinderOption(),
	)  {}

	public static function create(): self
	 {}

	public function getPattern(): string
	 {}

	public function setPattern(string $pattern): static
	 {}

	public function getOptions(): FinderOptionInterface
	 {}

	public function setOptions(FinderOptionInterface $options): static
	 {}

	/** @return list<EntityInterface> */
	public function entities(): array
	 {}

	public function iterator(): PathIteratorInterface
	 {}

	private function calculateEffectiveDirForPattern(?string $pattern = null): PathInterface
	 {}

	private function extractPatternDirPart(string $pattern): string
	 {}

	private function globMetaRegex(): string
	 {}

	private function resolveDirAgainstBase(string $dirPart, string $basePath): string
	 {}

	private function isValid(PathInterface $path): bool
	 {}

	/** @return list<string> */
	private function patternsForMatch(): array
	 {}

	/** @return list<string> */
	private function expandGlobBraces(string $pattern): array
	 {}

	private function pathMatchesGlobPattern(PathInterface $path, string $pattern): bool
	 {}

	private function firstGlobMetaPos(string $path): int|false
	 {}

	private function extractGlobFilenamePart(string $pattern, int $metaPos): string
	 {}

	private function normalizeGlobPart(string $globPart): string
	 {}

	private function fnmatchFlags(): int
	 {}

	private function pathMatchesGlob(
		string $normPath,
		string $normSearchDir,
		string $globPart,
		bool $onlyDir,
	): bool  {}
}
