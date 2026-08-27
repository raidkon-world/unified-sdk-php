<?php
declare(strict_types=1);

namespace raidkon\unified\fs\interfaces;

/**
 * Метаданные узла в unified FS.
 * Объект всегда привязан к Path; exists/isFile/… отражают состояние узла (могут быть false).
 * Поля с ?int / ?StatInfo / … — null, если узла нет или значение не применимо (не ошибка).
 * {@see \raidkon\unified\exceptions\fs\StatException} — если exists() и stat не удался.
 * При Rule::mute(FS) сбой stat → null (не false).
 * exists / isFile / … — bool; false легитимен, это не ошибка FS-op.
 */
interface EntityInfoInterface
{
    /** Путь, к которому относятся эти метаданные. */
    public function getPath(): PathInterface;

    /** Есть ли такой путь в unified FS (аналог file_exists). */
    public function exists(): bool;

    /** Обычный файл (аналог is_file). */
    public function isFile(): bool;

    /** Каталог (аналог is_dir). */
    public function isDir(): bool;

    /** Символическая ссылка (аналог is_link). */
    public function isLink(): bool;

    /** Можно ли читать (аналог is_readable). */
    public function isReadable(): bool;

    /** Можно ли писать (аналог is_writable). */
    public function isWritable(): bool;

    /** Можно ли выполнять как программу (аналог is_executable). */
    public function isExecutable(): bool;

    /** Размер в байтах (аналог filesize). null — не файл или ошибка. */
    public function getSize(): ?int;

    /**
     * Тип узла (аналог filetype).
     * null — узел не существует или ошибка stat.
     */
    public function getType(): ?PathType;

    /**
     * MIME-тип по содержимому/расширению (аналог mime_content_type).
     * null — не удалось определить.
     */
    public function getMimeContentType(): ?string;

    /** Время последней модификации содержимого, Unix timestamp (аналог filemtime). null — ошибка. */
    public function getModificationTime(): ?int;

    /** Время последнего доступа (чтения), Unix timestamp (аналог fileatime). null — ошибка. */
    public function getAccessTime(): ?int;

    /** Время изменения inode (метаданных), Unix timestamp (аналог filectime). null — ошибка. */
    public function getMetadataChangeTime(): ?int;

    /**
     * Права в восьмеричном виде, например 0644 (аналог fileperms & 07777).
     * null — ошибка stat.
     */
    public function getPerms(): ?int;

    /** UID владельца (аналог fileowner). null — ошибка. */
    public function getOwner(): ?int;

    /** GID группы (аналог filegroup). null — ошибка. */
    public function getGroup(): ?int;

    /** Номер inode (аналог fileinode). null — ошибка. */
    public function getInode(): ?int;

    /**
     * Полный stat() по пути с follow symlink.
     * null — узел не существует или ошибка stat.
     */
    public function getStat(): ?StatInfoInterface;

    /**
     * lstat() — stat без перехода по symlink (метаданные самой ссылки).
     * null — узел не существует или ошибка stat.
     */
    public function getLstat(): ?StatInfoInterface;

    /**
     * Куда указывает symlink (аналог readlink).
     * null — не ссылка или ошибка.
     */
    public function getLinkTarget(): ?string;

    /**
     * Длина цели symlink в байтах (аналог linkinfo).
     * null — не ссылка или ошибка.
     */
    public function getLinkInfo(): ?int;
}
