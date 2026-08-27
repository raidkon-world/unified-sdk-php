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
	) {
	}

	public static function create(): self
	{
		return new self();
	}

	public function getPattern(): string
	{
		return $this->pattern;
	}

	public function setPattern(string $pattern): static
	{
		$this->pattern = $pattern;

		return $this;
	}

	public function getOptions(): FinderOptionInterface
	{
		return $this->options;
	}

	public function setOptions(FinderOptionInterface $options): static
	{
		$this->options = $options;

		return $this;
	}

	/** @return list<EntityInterface> */
	public function entities(): array
	{
		return \iterator_to_array($this->iterator());
	}

	public function iterator(): PathIteratorInterface
	{
        $items = [];
        $path = $this->calculateEffectiveDirForPattern()->toNormalize();
        $pathAbs = $path->getNormalize(true);

        $iterOption = new IteratorOption(
            skipDotDirs: $this->options->isSkipDotDirs(),
            recursive: true,
        );
        $defaultFs = FsRegistry::resolve($path);
        $items[] = new EntitiesIterator($path, $iterOption, $defaultFs);

		foreach (FsRegistry::list() as $fsName) {
            if (!$fs = FsRegistry::get($fsName)) {
                continue;
            }
            if (get_class($defaultFs) === get_class($fs)) {
                continue;
            }
            if (str_starts_with($fs->getRootDir(), $pathAbs)) {
                $items[] = new EntitiesIterator($path, $iterOption, $fs);
            }
		}

		return new FilteredIterator($items, fn (EntityInterface $entity): bool => $this->isValid($entity->getPath()));
	}

	private function calculateEffectiveDirForPattern(?string $pattern = null): PathInterface
	{
		$pattern = $pattern ?? $this->getPattern();
		$dirPart = $this->extractPatternDirPart($pattern);

		$basePath = $this->options->getBase()?->getPath();
		if ($basePath === null || $basePath === '') {
			$cwd = \getcwd();
			$basePath = \is_string($cwd) ? $cwd : '';
		}

		$resolved = $this->resolveDirAgainstBase($dirPart, $basePath);
		$resolved = Path::normalize($resolved);

		$root = $this->options->getRoot();
		if ($root !== null) {
			$rootPath = Path::normalize($root->getPath());
			if (
				$rootPath !== ''
				&& $resolved !== $rootPath
				&& !\str_starts_with($resolved, $rootPath . '/')
			) {
				$resolved = $rootPath;
			}
		}

		return Path::of($resolved);
	}

	private function extractPatternDirPart(string $pattern): string
	{
		if (\preg_match($this->globMetaRegex(), $pattern, $match, PREG_OFFSET_CAPTURE)) {
			$prefix = \substr($pattern, 0, (int) $match[0][1]);
			$slash = \strrpos($prefix, '/');
			if ($slash === false) {
				return '';
			}

			return \rtrim(\substr($prefix, 0, $slash), '/');
		}

		if (\str_ends_with($pattern, '/')) {
			return \rtrim($pattern, '/');
		}

		$dir = \dirname($pattern);

		return ($dir === '.' || $dir === '\\') ? '' : $dir;
	}

	private function globMetaRegex(): string
	{
		return $this->options->isExpandBraces()
			? '#[*?[{]#'
			: '#[*?\[]#';
	}

	private function resolveDirAgainstBase(string $dirPart, string $basePath): string
	{
		if ($dirPart === '' || $dirPart === '.') {
			return $basePath;
		}

		if (
			\preg_match('#^[a-zA-Z][a-zA-Z0-9+.-]*://#', $dirPart) === 1
			|| \str_starts_with($dirPart, '/')
		) {
			return $dirPart;
		}

		$base = \rtrim($basePath, '/');

		return ($base !== '' ? $base : '') . '/' . \ltrim($dirPart, '/');
	}

	private function isValid(PathInterface $path): bool
	{
		$entity = $path->entity();
		$filter = $this->options->getFilterCallback();
		if ($filter !== null && !$filter($entity)) {
			return false;
		}

		foreach ($this->patternsForMatch() as $pattern) {
			if ($this->pathMatchesGlobPattern($path, $pattern)) {
				return true;
			}
		}

		return false;
	}

	/** @return list<string> */
	private function patternsForMatch(): array
	{
		$pattern = $this->getPattern();
		if ($this->options->isExpandBraces() && \defined('GLOB_BRACE')) {
			return $this->expandGlobBraces($pattern);
		}

		return [$pattern];
	}

	/** @return list<string> */
	private function expandGlobBraces(string $pattern): array
	{
		if (\preg_match('#^(.*)\{([^}]+)\}(.*)$#', $pattern, $m) !== 1) {
			return [$pattern];
		}

		$patterns = [];
		foreach (\explode(',', $m[2]) as $alt) {
			\array_push($patterns, ...$this->expandGlobBraces($m[1] . $alt . $m[3]));
		}

		return $patterns;
	}

	private function pathMatchesGlobPattern(PathInterface $path, string $pattern): bool
	{
		$entity = $path->entity();
		$onlyDir = $this->options->isOnlyDirectories() || \str_ends_with($pattern, '/');

		if ($onlyDir && !$entity->isDir()) {
			return false;
		}

		$normPath = Path::normalize($path->getNormalize(true));

		if (\fnmatch($pattern, $normPath, $this->fnmatchFlags())) {
			return true;
		}

		$cwd = \getcwd();
		if (\is_string($cwd) && $cwd !== '') {
			$cwd = \rtrim(Path::normalize($cwd), '/');
			if (\str_starts_with($normPath, $cwd . '/')) {
				$relativePath = \substr($normPath, \strlen($cwd) + 1);
				$relativePattern = $pattern;
				if (\str_starts_with($pattern, $cwd . '/')) {
					$relativePattern = \substr($pattern, \strlen($cwd) + 1);
				}
				if (
					$relativePath === $relativePattern
					|| \fnmatch($relativePattern, $relativePath, $this->fnmatchFlags())
				) {
					return true;
				}
			}
		}

		$metaPos = $this->firstGlobMetaPos($pattern);
		if ($metaPos === false) {
			if (!$this->options->isMatchLiteralWhenNoWildcards()) {
				return true;
			}

			$candidate = Path::normalize($path->getNormalize(true));
			$normalizedPattern = Path::normalize($pattern);
			if ($candidate === $normalizedPattern) {
				return true;
			}

			if (\fnmatch($pattern, $candidate, $this->fnmatchFlags())) {
				return true;
			}

			if (\str_contains($pattern, '/')) {
				$cwd = \getcwd();
				if (\is_string($cwd) && $cwd !== '') {
					$cwd = \rtrim(Path::normalize($cwd), '/');
					if (\str_starts_with($candidate, $cwd . '/')) {
						$relative = \substr($candidate, \strlen($cwd) + 1);
						if (
							$relative === $normalizedPattern
							|| \fnmatch($pattern, $relative, $this->fnmatchFlags())
						) {
							return true;
						}
					}
				}

				return false;
			}

			return \fnmatch($pattern, $path->getInfo()->getBasename() ?? '', $this->fnmatchFlags());
		}

		// ISSUE-010: keep literal prefix before the first wildcard in the filename (e.g. C*.php, not *.php).
		$globPart = $this->normalizeGlobPart($this->extractGlobFilenamePart($pattern, $metaPos));
		$searchDir = Path::normalize(
			$this->calculateEffectiveDirForPattern($pattern)->getNormalize(true),
		);
		$normPath = Path::normalize($path->getNormalize(true));

		return $this->pathMatchesGlob($normPath, $searchDir, $globPart, $onlyDir);
	}

	private function firstGlobMetaPos(string $path): int|false
	{
		if (\preg_match($this->globMetaRegex(), $path, $match, PREG_OFFSET_CAPTURE)) {
			return (int) $match[0][1];
		}

		return false;
	}

	private function extractGlobFilenamePart(string $pattern, int $metaPos): string
	{
		$prefix = \substr($pattern, 0, $metaPos);
		$slash = \strrpos($prefix, '/');
		if ($slash === false) {
			return \substr($pattern, $metaPos);
		}

		return \substr($pattern, $slash + 1);
	}

	private function normalizeGlobPart(string $globPart): string
	{
		if (\str_starts_with($globPart, '**') && !\str_starts_with($globPart, '**/')) {
			$rest = \substr($globPart, 2);
			if ($rest !== '' && $rest[0] !== '/') {
				return '**/' . $rest;
			}
		}

		return $globPart;
	}

	private function fnmatchFlags(): int
	{
		if ($this->options->isNoBackslashEscape() && \defined('FNM_NOESCAPE')) {
			return \FNM_NOESCAPE;
		}

		return \defined('FNM_PATHNAME') ? \FNM_PATHNAME : 0;
	}

	private function pathMatchesGlob(
		string $normPath,
		string $normSearchDir,
		string $globPart,
		bool $onlyDir,
	): bool {
		$normSearchDir = \rtrim($normSearchDir, '/');
		if ($normSearchDir === '') {
			$normSearchDir = '/';
		}

		if ($normSearchDir !== '/') {
			if ($normPath !== $normSearchDir && !\str_starts_with($normPath, $normSearchDir . '/')) {
				return false;
			}
		}

		$rel = $normSearchDir === '/'
			? \ltrim($normPath, '/')
			: ($normPath === $normSearchDir ? '' : \substr($normPath, \strlen($normSearchDir) + 1));

		if ($rel === false || $rel === '') {
			return false;
		}

		if ($onlyDir) {
			if (\str_contains($rel, '/')) {
				return false;
			}

			return \fnmatch($globPart, $rel, $this->fnmatchFlags());
		}

		if (\str_starts_with($globPart, '**/')) {
			$tail = \substr($globPart, 3);

			return \str_contains($rel, '/') && \fnmatch($tail, \basename($rel), $this->fnmatchFlags());
		}

		if ($globPart === '**') {
			return \str_contains($rel, '/');
		}

		if (!\str_contains($globPart, '/')) {
			if (\str_contains($rel, '/')) {
				return false;
			}

			return \fnmatch($globPart, $rel, $this->fnmatchFlags());
		}

		return \fnmatch($globPart, $rel, $this->fnmatchFlags());
	}
}
