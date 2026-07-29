<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Разбор пути на части ({@see pathinfo()}) и URI ({@see parse_url()}).
 * Не требует существования файла в FS — только строковая семантика.
 */
interface PathInfoInterface
{
    /** Путь, который разбирается. */
    public function getPath(): PathInterface;

    /** Абсолютный путь (`/…` или `scheme://…`). */
    public function isAbsolute(): bool;

    /** PATHINFO_DIRNAME — каталог (аналог dirname). null — нет каталога. */
    public function getDirname(int $levels = 1): ?string;

    /** PATHINFO_BASENAME — имя с расширением (аналог basename). null — нет имени. */
    public function getBasename(): ?string;

    /**
     * PATHINFO_EXTENSION — расширение после последней точки.
     * null — расширения нет (как у PHP pathinfo без точки).
     */
    public function getExtension(): ?string;

    /**
     * PATHINFO_FILENAME — имя файла без расширения.
     * Для `archive.tar.gz` → `archive.tar` (как у PHP pathinfo).
     */
    public function getFilename(): ?string;

    /** Схема stream-URI (`file`, `vfs`, `ftp`, …). null — нет схемы. */
    public function getScheme(): ?string;

    /** Хост stream-URI. null — нет хоста. */
    public function getHost(): ?string;

    /** Порт stream-URI. null — порт не указан. */
    public function getPort(): ?int;

    /** Пользователь stream-URI. null — не указан. */
    public function getUser(): ?string;

    /** Пароль stream-URI. null — не указан. */
    public function getPassword(): ?string;
}
