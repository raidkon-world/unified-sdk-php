<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

interface FsRegistryInterface
{
    public static function register(string $pathPrefix, FsInterface $handler, int $priority = 0): void;

    public static function unregister(FsInterface $handler): void;

    public static function unregisterByPrefix(string $pathPrefix): void;

    public static function clear(): void;

    public static function has(string $pathPrefix): bool;

    /**
     * @return list<string> зарегистрированные path-префиксы (stream)
     */
    public static function list(): array;

    /**
     * Handler по точному pathPrefix из register().
     *
     * @return null — prefix не зарегистрирован
     */
    public static function get(string $pathPrefix): ?FsInterface;

    /**
     * Handler для пути (longest prefix match, иначе C NativeFs).
     */
    public static function resolve(PathInterface $path): FsInterface;

    /**
     * Синглтон raidkon\\unified\\fs\\handler\\native\\Fs — без учёта registry.
     */
    public static function native(): FsInterface;
}
