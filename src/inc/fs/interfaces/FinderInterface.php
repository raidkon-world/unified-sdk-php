<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

interface FinderInterface
{
	public function getPattern(): string;

	public function setPattern(string $pattern): static;

	public function getOptions(): FinderOptionInterface;

	public function setOptions(FinderOptionInterface $options): static;
}
