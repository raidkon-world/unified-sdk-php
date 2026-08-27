<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

interface AliasRegistryInterface
{
    /**
     * @param string|list<string> $dest handler root или список handler roots для mount
     */
    public static function register(
        string $mount,
        string|array $dest,
        bool $replace = true,
        ?string $default = null,
    ): void;

    public static function unregister(string $mount): void;

    public static function clear(): void;

    public static function has(string $mount): bool;

    /**
     * @return list<string> зарегистрированные mount-префиксы
     */
    public static function list(): array;

    /**
     * handler-path → mount-path. Сопоставление по любому handler root mount'а.
     * Без совпадения — путь без изменений.
     */
    public static function resolve(string $path): string;
}
