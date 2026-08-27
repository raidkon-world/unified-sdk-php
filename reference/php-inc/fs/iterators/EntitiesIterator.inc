<?php
declare(strict_types=1);

namespace raidkon\unified\fs\iterators;

use raidkon\unified\fs\FsRegistry;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\IteratorOption;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\Path;

/** Рекурсивный обход потомков пути; FS отдаёт только прямых детей. */
final class EntitiesIterator implements PathIteratorInterface
{
	private int $index = 0;

	private IteratorOption $option;

	private PathInterface $rootPath;

	private PathIteratorInterface $iterator;

	/** @var list<PathIteratorInterface> */
	private array $iteratorStack = [];

	public function __construct(
		PathInterface $rootPath,
		?IteratorOption $option = null,
		private ?FsInterface $fs = null,
	) {
		$this->rootPath = $rootPath;
		$this->option = $option ?? new IteratorOption();
		$this->reset();
	}

	public function current(): EntityInterface
	{
		if (!$this->option->skipDotDirs && $this->index < 2) {
			if ($this->index === 0) {
				return $this->rootPath->entity();
			}

			return $this->rootPath->dirname()->entity();
		}

		return $this->iterator->current();
	}

	public function key(): int
	{
		return $this->index;
	}

	public function next(): void
	{
		$this->index++;

		if (!$this->option->skipDotDirs && $this->index < 2) {
			return;
		}

		if ($this->option->recursive && $this->iterator->valid()) {
			$entity = $this->iterator->current();
			if (\is_dir($entity->getPath()->getPath())) {
				$this->iteratorStack[] = $this->iterator;
				$fs = $this->fs ?? FsRegistry::resolve($entity->getPath());
				$this->iterator = $fs->entities($entity->getPath()->getPath());

				return;
			}
		}

		$this->iterator->next();
		$this->resumeAfterExhausted();
	}

	public function valid(): bool
	{
		if (!$this->option->skipDotDirs && $this->index < 2) {
			return true;
		}

		return $this->iterator->valid();
	}

	public function rewind(): void
	{
		$this->reset();
	}

	private function reset(): void
	{
		$this->index = 0;
		$this->iteratorStack = [];
		$fs = $this->fs ?? FsRegistry::resolve($this->rootPath);
		$this->iterator = $fs->entities($this->rootPath->getPath());
	}

	private function resumeAfterExhausted(): void
	{
		while (!$this->iterator->valid() && $this->iteratorStack !== []) {
			$this->iterator = \array_pop($this->iteratorStack);
			$this->iterator->next();
		}
	}
}
