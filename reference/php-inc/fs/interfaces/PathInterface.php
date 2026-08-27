<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

interface PathInterface
{
    public function __toString(): string;


    public function entity(): EntityInterface;

    /**
     * @return list<EntityInterface>
     */
    public function entities(?EntitiesOptionInterface $option = null): array;

    public function iterator(?EntitiesOptionInterface $option = null): PathIteratorInterface;

    /**
     * @return null при ошибке и Rule::mute(FS)
     *
     * @throws \raidkon\unified\exceptions\fs\NotFoundException
     * @throws \raidkon\unified\exceptions\fs\NotReadableException
     * @throws \raidkon\unified\exceptions\fs\ReadException
     */
    public function getContent(?ReadOptionInterface $option = null): ?string;

    /**
     * @return null при ошибке и Rule::mute(FS)
     *
     * @throws \raidkon\unified\exceptions\fs\NotWritableException
     * @throws \raidkon\unified\exceptions\fs\WriteException
     * @throws \raidkon\unified\exceptions\fs\AlreadyExistsException
     */
    public function putContent(string $data, ?WriteOptionInterface $option = null): ?int;

    /** Исходный путь, заданный при создании / setPath (без resolve mount). */
    public function getPath(): string;

    public function setPath(string $path): static;

    public function toNormalize(): static;

    /**
     * Нормализованный путь (относительный или абсолютный в unified cwd).
     * $absolute=true — абсолютный путь в unified cwd.
     */
    public function getNormalize(?bool $absolute = false): string;

    /** Разбор пути на части (аналог pathinfo / parse_url). */
    public function getInfo(): PathInfoInterface;

    public function dirname(int $levels = 1): PathInterface;
}
