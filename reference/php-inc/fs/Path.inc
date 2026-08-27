<?php
declare(strict_types=1);

namespace raidkon\unified\fs;

use raidkon\unified\fs\iterators\FilteredIterator;
use raidkon\unified\fs\iterators\EntitiesIterator;
use raidkon\unified\fs\EntitiesOption;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\EntitiesOptionInterface;
use raidkon\unified\fs\interfaces\PathInfoInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\interfaces\ReadOptionInterface;
use raidkon\unified\fs\interfaces\WriteOptionInterface;

final class Path implements PathInterface
{
	private function __construct(private string $path)
	{
	}

    public static function absolute(string $path): string
    {
        return self::of($path)->getNormalize(true);
    }

	public static function normalize(string $path): string
    {
        return self::of($path)->getNormalize();
    }

	public static function of(string $path): self
	{
		return new self($path);
	}

	public function __toString(): string
	{
		return $this->path;
	}

	public function getPath(): string
	{
		return $this->path;
	}

	public function setPath(string $path): static
	{
		$new = clone $this;
		$new->path = $path;
		return $new;
	}

	public function toNormalize(): static
	{
		$new = clone $this;
		$new->path = $this->getNormalize();

		return $new;
	}

	public function getNormalize(?bool $absolute = false): string
	{
		$path = \raidkon\unified\fs\handler\path\normalize($this->path);

		if ($absolute) {
			return AliasRegistry::resolve(\raidkon\unified\fs\handler\path\absolute($path));
		}

		return $path;
	}

	public function getInfo(): PathInfoInterface
	{
		return new PathInfo($this);
	}

	public function dirname(int $levels = 1): PathInterface
	{
		return Path::of(AliasRegistry::resolve(\dirname($this->path, $levels)));
	}

	public function entity(): EntityInterface
	{
		return new Entity($this);
	}

	/** @return list<EntityInterface> */
	public function entities(?EntitiesOptionInterface $option = null): array
	{
		if (!$this->entity()->getInfo()->isDir()) {
			return [];
		}

		return \iterator_to_array($this->iterator($option));
	}

	public function iterator(?EntitiesOptionInterface $option = null): PathIteratorInterface
	{
		$option ??= new EntitiesOption();

		$iterator = new EntitiesIterator($this, $option->createIteratorOptions());

		if ($option->getFilter() === null) {
			return $iterator;
		}

		return new FilteredIterator($iterator, $option->getFilter());
	}

	public function getContent(?ReadOptionInterface $option = null): ?string
	{
		return $this->entity()->getContent($option);
	}

	public function putContent(string $data, ?WriteOptionInterface $option = null): ?int
	{
		return $this->entity()->putContent($data, $option);
	}
}
