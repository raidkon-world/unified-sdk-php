<?php
declare(strict_types=1);

namespace raidkon\unified\fs\iterators;

use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;

final class FilteredIterator implements PathIteratorInterface
{
	private int $position = 0;

	private int $iteratorIndex = 0;

	private ?PathIteratorInterface $inner = null;

	private ?EntityInterface $current = null;

	/** @var list<PathIteratorInterface> */
	private array $iterators;

	/**
	 * @param list<PathIteratorInterface>|PathIteratorInterface $iterators
	 */
	public function __construct(
		array|PathIteratorInterface $iterators,
		private \Closure $filter,
	) {
		$this->iterators = \is_array($iterators) ? $iterators : [$iterators];
		foreach ($this->iterators as $iterator) {
			if (!$iterator instanceof PathIteratorInterface) {
				throw new \InvalidArgumentException('Iterator must implement PathIteratorInterface');
			}
		}
	}

	public function current(): EntityInterface
	{
		if ($this->current === null) {
			throw new \LogicException('Iterator is not on a valid element');
		}

		return $this->current;
	}

	public function key(): int
	{
		return $this->position;
	}

	public function next(): void
	{
		$this->position++;
		if ($this->inner !== null) {
			$this->inner->next();
		}
		$this->advance();
	}

	public function valid(): bool
	{
		return $this->current !== null;
	}

	public function rewind(): void
	{
		$this->position = 0;
		$this->iteratorIndex = 0;
		$this->current = null;
		$this->inner = null;
		$this->activateIterator(0);
		$this->advance();
	}

	private function activateIterator(int $index): void
	{
		if ($index >= \count($this->iterators)) {
			$this->iteratorIndex = $index;
			$this->inner = null;

			return;
		}

		$this->iteratorIndex = $index;
		$this->inner = $this->iterators[$index];
		$this->inner->rewind();
	}

	private function advance(): void
	{
		while ($this->inner !== null) {
			while ($this->inner->valid()) {
				$entity = $this->inner->current();
				if (($this->filter)($entity)) {
					$this->current = $entity;

					return;
				}
				$this->inner->next();
			}

			$this->activateIterator($this->iteratorIndex + 1);
		}

		$this->current = null;
	}
}
