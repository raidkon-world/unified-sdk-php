<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\phar;

use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\interfaces\StatInfoInterface;
use function raidkon\unified\polyfill\fs\statInfoFromArray;

final class PathInfo implements EntityInfoInterface
{
    /** @param array<string, mixed> $entry */
    public function __construct(
        private readonly PathInterface $path,
        private readonly array $entry,
        private readonly Meta $meta,
    ) {
    }

    public function getPath(): PathInterface
    {
        return $this->path;
    }

    public function exists(): bool
    {
        return true;
    }

    public function isFile(): bool
    {
        return ($this->entry['type'] ?? '') === 'file';
    }

    public function isDir(): bool
    {
        return ($this->entry['type'] ?? '') === 'dir';
    }

    public function isLink(): bool
    {
        return ($this->entry['type'] ?? '') === 'link';
    }

    public function isReadable(): bool
    {
        return ($this->mode() & 0o400) !== 0;
    }

    public function isWritable(): bool
    {
        return ($this->mode() & 0o200) !== 0;
    }

    public function isExecutable(): bool
    {
        $perms = $this->getPerms();

        return $perms !== null && ($perms & 0o111) !== 0;
    }

    public function getSize(): ?int
    {
        return $this->getLstat()?->size;
    }

    public function getType(): ?PathType
    {
        return $this->getLstat()?->pathType();
    }

    public function getMimeContentType(): ?string
    {
        return null;
    }

    public function getModificationTime(): ?int
    {
        return $this->getLstat()?->mtime;
    }

    public function getAccessTime(): ?int
    {
        return $this->getLstat()?->atime;
    }

    public function getMetadataChangeTime(): ?int
    {
        return $this->getLstat()?->ctime;
    }

    public function getPerms(): ?int
    {
        return $this->getLstat()?->perms();
    }

    public function getOwner(): ?int
    {
        return $this->getLstat()?->uid;
    }

    public function getGroup(): ?int
    {
        return $this->getLstat()?->gid;
    }

    public function getInode(): ?int
    {
        $ino = $this->getLstat()?->ino;

        return $ino !== 0 ? $ino : null;
    }

    public function getStat(): ?StatInfoInterface
    {
        if ($this->isLink()) {
            $target = $this->getLinkTarget();
            if ($target === null || $target === '') {
                return $this->getLstat();
            }
            $resolved = $this->meta->getEntry($target) ?? $this->meta->resolveEntry($target);
            if ($resolved === null) {
                return $this->getLstat();
            }

            return self::statFromEntry($resolved, $this->meta, true);
        }

        return $this->getLstat();
    }

    public function getLstat(): ?StatInfoInterface
    {
        return self::statFromEntry($this->entry, $this->meta, false);
    }

    public function getLinkTarget(): ?string
    {
        if (!$this->isLink()) {
            return null;
        }
        $target = (string) ($this->entry['target'] ?? '');

        return $target !== '' ? $target : null;
    }

    public function getLinkInfo(): ?int
    {
        $target = $this->getLinkTarget();

        return $target !== null ? \strlen($target) : null;
    }

    private function mode(): int
    {
        $type = (string) ($this->entry['type'] ?? 'file');
        $mode = (int) ($this->entry['mode'] ?? $this->meta->defaultFileMode());

        return match ($type) {
            'dir' => ($mode & 0o7777) | 0o040000,
            'link' => ($mode & 0o7777) | 0o120000,
            default => $mode & 0o7777,
        };
    }

    /** @param array<string, mixed> $entry */
    private static function statFromEntry(array $entry, Meta $meta, bool $followLink): ?StatInfo
    {
        $type = (string) ($entry['type'] ?? 'file');
        if ($type === 'link' && $followLink) {
            $target = (string) ($entry['target'] ?? '');
            if ($target === '') {
                return null;
            }
            $resolved = $meta->getEntry($target) ?? $meta->resolveEntry($target);
            if ($resolved === null) {
                return null;
            }

            return self::statFromEntry($resolved, $meta, true);
        }

        $mode = (int) ($entry['mode'] ?? $meta->defaultFileMode());
        $mode = match ($type) {
            'dir' => ($mode & 0o7777) | 0o040000,
            'link' => ($mode & 0o7777) | 0o120000,
            default => $mode & 0o7777,
        };
        $uid = (int) ($entry['uid'] ?? $meta->defaultUid());
        $gid = (int) ($entry['gid'] ?? $meta->defaultGid());
        $size = $type === 'file' ? (int) ($entry['size'] ?? 0) : 0;
        $now = \time();

        return statInfoFromArray([
            'dev' => 0,
            'ino' => 0,
            'mode' => $mode,
            'nlink' => 1,
            'uid' => $uid,
            'gid' => $gid,
            'rdev' => 0,
            'size' => $size,
            'atime' => $now,
            'mtime' => $now,
            'ctime' => $now,
            'blksize' => -1,
            'blocks' => -1,
        ]);
    }
}
