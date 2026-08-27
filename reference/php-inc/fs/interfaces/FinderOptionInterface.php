<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Опции поиска по паттерну (glob-флаги и параметры обхода).
 */
interface FinderOptionInterface
{
    public function isMarkDirectories(): bool;

    public function isSortResults(): bool;

    public function isMatchLiteralWhenNoWildcards(): bool;

    public function isNoBackslashEscape(): bool;

    public function isOnlyDirectories(): bool;

    public function isStopOnReadError(): bool;

    public function isExpandBraces(): bool;

    public function getRoot(): ?PathInterface;

    public function setRoot(?PathInterface $path): static;

    public function getBase(): ?PathInterface;

    public function setBase(?PathInterface $path): static;

    public function getReadMode(): PathMode;

    public function setReadMode(PathMode $mode): static;

    public function isSkipDotDirs(): bool;

    public function setSkipDotDirs(bool $skip = true): static;

    /**
     * @param \Closure(EntityInterface): bool $callback
     */
    public function setFilterCallback(\Closure $callback): static;

    public function hasFilterCallback(): bool;

    public function clearFilterCallback(): static;

    /** @return \Closure(EntityInterface): bool|null */
    public function getFilterCallback(): ?\Closure;
}
