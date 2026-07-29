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
	 {}

    public static function absolute(string $path): string
     {}

	public static function normalize(string $path): string
     {}

	public static function of(string $path): self
	 {}

	public function __toString(): string
	 {}

	public function getPath(): string
	 {}

	public function setPath(string $path): static
	 {}

	public function toNormalize(): static
	 {}

	public function getNormalize(?bool $absolute = false): string
	 {}

	public function getInfo(): PathInfoInterface
	 {}

	public function dirname(int $levels = 1): PathInterface
	 {}

	public function entity(): EntityInterface
	 {}

	/** @return list<EntityInterface> */
	public function entities(?EntitiesOptionInterface $option = null): array
	 {}

	public function iterator(?EntitiesOptionInterface $option = null): PathIteratorInterface
	 {}

	public function getContent(?ReadOptionInterface $option = null): ?string
	 {}

	public function putContent(string $data, ?WriteOptionInterface $option = null): ?int
	 {}
}
