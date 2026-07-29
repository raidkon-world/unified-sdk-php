<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\phar;

use Phar;
use raidkon\unified\exceptions\fs\NotFoundException;
use raidkon\unified\fs\DirOption;
use raidkon\unified\fs\HashOption;
use raidkon\unified\fs\OpenOption;
use raidkon\unified\fs\ReadOption;
use raidkon\unified\fs\WriteOption;
use raidkon\unified\fs\interfaces\DirOptionInterface;
use raidkon\unified\fs\interfaces\HashOptionInterface;
use raidkon\unified\fs\interfaces\OpenOptionInterface;
use raidkon\unified\fs\interfaces\ReadOptionInterface;
use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\interfaces\RegistryFilesInterface;
use raidkon\unified\fs\interfaces\WriteMode;
use raidkon\unified\fs\interfaces\WriteOptionInterface;
use raidkon\unified\fs\iterators\ListIterator;
use raidkon\unified\fs\Path;
use raidkon\unified\fs\RegistryFilesInit;
use raidkon\unified\stream\interfaces\StreamInterface;

final class Fs implements FsInterface
{
    public const PACK_MOUNT = '/container/app';

    private string $mountPath;
    private string $pharPath;
    /** @var array<string, string> */
    private array $runtimeOverlay = [];
    private bool $allowWrite = false;
    private bool $autoSave = true;
    private bool $buffering = false;

    public function __construct(private Phar $phar, private Meta $meta, string $mountPath, bool $allowWrite = false, bool $autoSave = true)
    {
        $this->mountPath = \rtrim($mountPath, '/');
        $this->pharPath = $phar->getPath();
        $this->allowWrite = $allowWrite;
        $this->autoSave = $autoSave;
    }

    public static function fromFile(
        string $path,
        string $mount = self::PACK_MOUNT,
        ?string $journal = null,
        bool $allowWrite = false,
    ): self {
        unset($journal);
        if (!\is_file($path)) {
            throw new NotFoundException('missing phar file: ' . $path);
        }
        $pharPath = \realpath($path);
        if ($pharPath === false) {
            throw new NotFoundException('cannot resolve phar path: ' . $path);
        }
        $meta = Meta::load($pharPath);
        if ($meta->toArray()['phar'] === '') {
            $meta->setPharFile($pharPath);
        }

        return new self(new Phar($pharPath), $meta, $mount, $allowWrite, autoSave: false);
    }

    public function isBuffering(): bool
    {
        return true;
    }

    public function startBuffering(): void
    {
        if ($this->buffering) {
            return;
        }

        $started = $this->withWritablePhar(static function (Phar $phar): bool {
            $phar->startBuffering();

            return true;
        });
        if ($started !== false) {
            $this->buffering = true;
        }
    }

    public function stopBuffering(): void
    {
        if ($this->buffering) {
            $this->withWritablePhar(static function (Phar $phar): bool {
                $phar->stopBuffering();

                return true;
            });
            $this->buffering = false;
        }

        if ($this->isWriteAllowed() && $this->meta !== null) {
            $this->ensurePharStub();
            $this->saveMeta();
        }
    }

    public function initRegistryFiles(RegistryFilesInterface $registry): void
    {
        RegistryFilesInit::apply($this, $registry);
    }

    private function saveMeta(): void
    {
        $this->meta->saveToPhar($this->phar);
    }

    private function ensurePharStub(): void
    {
        if ($this->phar->getStub()) {
            return;
        }

        $alias = (string)($this->meta->toArray()['alias'] ?? Meta::DEFAULT_ALIAS);
        $this->withWritablePhar(static function (Phar $phar) use ($alias): void {
            $phar->setStub(<<<STUB
<?php
Phar::mapPhar('{$alias}');
__HALT_COMPILER();
STUB
            );
        });
    }

    public function getRootDir(): string
    {
        return $this->mountPath;
    }

    public function isOwn(string $path): bool
    {
        return $this->isPathOwn(Path::of($path));
    }

    protected function isPathOwn(Path $path): bool
    {
        $cononical = $path->getNormalize(true);
        return $cononical === $this->mountPath || \str_starts_with($cononical, $this->mountPath . '/');
    }

    private function assertOwnPath(string $path): void
    {
        if (!$this->isOwn($path)) {
            throw new NotFoundException();
        }
    }

    public function entities(string $path): PathIteratorInterface
    {
        $this->assertOwnPath($path);

        
        if (!$this->pathIsDir($path)) {
            return new ListIterator([]);
        }

        return new ListIterator($this->listChildPaths($path));
    }

    public function clearCache(?string $path): void
    {
        if ($path !== null) {
            $this->assertOwnPath($path);
        }
    }

    public function getInfo(string $path): EntityInfoInterface
    {
        $path = Path::of($path);

        $internal = $this->toInternalPath($path);

        if ($internal === null) {
            throw new NotFoundException();
        }

        $entry = $this->meta->getEntry($internal);

        if ($entry === null) {
            throw new NotFoundException();
        }

        return new PathInfo($path, $entry, $this->meta);
    }

    public function getContent(string $path, ?ReadOptionInterface $option = null): ?string
    {
        $this->assertOwnPath($path);

        $option ??= new ReadOption();
        $content = $this->readPharAtPath(
            $path,
            $option->isUseIncludePath(),
            $option->getContext(),
            $option->getOffset(),
            $option->getLength(),
        );

        return $content !== false ? $content : null;
    }

    public function putContent(string $path, string $data, ?WriteOptionInterface $option = null): ?int
    {
        $this->assertOwnPath($path);

        $option ??= new WriteOption();
        
        if ($option->getMode() === WriteMode::Append) {
            $existing = $this->readContentsAtPath($path);
            if (\is_string($existing)) {
                $data = $existing . $data;
            }
        }
        $written = $this->put($path, $data);

        return $written !== false ? (int) $written : null;
    }

    public function open(string $path, string $mode, ?OpenOptionInterface $option = null): ?StreamInterface
    {
        $this->assertOwnPath($path);

        
        $contents = $this->readPharAtPath($path);
        if ($contents === false) {
            return null;
        }

        $persist = $this->isWriteAllowed()
            ? fn (string $data): bool => $this->put($path, $data) !== false
            : null;

        return FileContentStream::of($contents, $mode, $path, $persist);
    }

    public function hash(string $path, string $algorithm, ?HashOptionInterface $option = null): ?string
    {
        $this->assertOwnPath($path);

        $option ??= new HashOption();
        
        if (\strtolower($algorithm) === 'md5' && !$option->isBinary()) {
            $hash = $this->md5FileAtPath($path, false);
            if (\is_string($hash)) {
                return $hash;
            }
        }
        $content = $this->readPharAtPath($path);
        if ($content === false) {
            return null;
        }

        $hash = \hash($algorithm, $content, $option->isBinary());

        return \is_string($hash) ? $hash : null;
    }

    public function setChmod(string $path, int $permissions): ?bool
    {
        $this->assertOwnPath($path);

        $internal = $this->toInternalPath($path);
        if ($internal === null || $this->meta->getEntry($internal) === null) {
            return false;
        }

        $this->meta->setEntryChmod($internal, $permissions, false);

        return true;
    }

    public function setChown(string $path, int|string $user): ?bool
    {
        $this->assertOwnPath($path);

        $internal = $this->toInternalPath($path);
        if ($internal === null || $this->meta->getEntry($internal) === null) {
            return false;
        }

        $uid = \is_int($user) ? $user : (int) $user;
        $own = $this->meta->getOwn($internal);
        $this->meta->setEntryChown($internal, $uid, $own['gid']);

        return true;
    }

    public function setChgrp(string $path, int|string $group): ?bool
    {
        $this->assertOwnPath($path);

        $internal = $this->toInternalPath($path);
        if ($internal === null || $this->meta->getEntry($internal) === null) {
            return false;
        }

        $gid = \is_int($group) ? $group : (int) $group;
        $own = $this->meta->getOwn($internal);
        $this->meta->setEntryChown($internal, $own['uid'], $gid);

        return true;
    }

    public function touch(string $path, ?int $mtime = null, ?int $atime = null): ?bool
    {
        $this->assertOwnPath($path);

        if ($this->pathExists($path)) {
            return true;
        }

        return $this->put($path, '') !== false;
    }

    public function unlink(string $path, ?StreamInterface $context = null): ?bool
    {
        $this->assertOwnPath($path);

        return $this->unlinkPath($path) ? true : false;
    }

    public function mkdir(string $path, ?DirOptionInterface $option = null): ?bool
    {
        $this->assertOwnPath($path);

        $option ??= new DirOption();

        return $this->mkdirAtPath($path, $option->getPermissions(), $option->isRecursive()) ? true : false;
    }

    public function rmdir(string $path, ?StreamInterface $context = null): ?bool
    {
        $this->assertOwnPath($path);

        return $this->rmdirAtPath($path) ? true : false;
    }

    public function renameTo(string $path, string $destination, ?StreamInterface $context = null): ?bool
    {
        $this->assertOwnPath($path);
        $this->assertOwnPath($destination);

        return false;
    }

    public function copyTo(string $path, string $destination, ?StreamInterface $context = null): ?bool
    {
        $this->assertOwnPath($path);
        $this->assertOwnPath($destination);

        return false;
    }

    public function linkTo(string $path, string $link, ?StreamInterface $context = null): ?bool
    {
        $this->assertOwnPath($path);
        $this->assertOwnPath($link);

        return false;
    }

    public function symlinkTo(string $path, string $target): ?bool
    {
        $this->assertOwnPath($path);

        return $this->symlink($target, $path) ? true : false;
    }

    public function realpath(string $path): ?string
    {
        $this->assertOwnPath($path);

        

        return $this->pathExists($path) ? $this->normalizePath($path) : null;
    }

    public function isUpload(string $path): bool
    {
        $this->assertOwnPath($path);

        return false;
    }

    public function moveUpload(string $from, string $to): bool
    {
        $this->assertOwnPath($from);
        $this->assertOwnPath($to);

        return false;
    }

    public function diskFreeSpace(?string $path): float|false
    {
        if ($path !== null) {
            $this->assertOwnPath($path);
        }

        return $this->pharPath !== '' ? \disk_free_space($this->pharPath) : false;
    }

    public function diskTotalSpace(?string $path): float|false
    {
        if ($path !== null) {
            $this->assertOwnPath($path);
        }

        return $this->pharPath !== '' ? \disk_total_space($this->pharPath) : false;
    }

    private function readContentsAtPath(
        string $path,
        bool   $useIncludePath = false,
        ?StreamInterface $context = null,
        int    $offset = 0,
        ?int   $length = null,
    ): string|false
    {
        $this->assertOwnPath($path);

        return $this->readPharAtPath($path, $useIncludePath, $context, $offset, $length);
    }

    private function md5FileAtPath(string $path, bool $binary = false): string|false
    {
        $data = $this->readContentsAtPath($path);
        if ($data === false) {
            return false;
        }

        return $binary ? \md5($data, true) : \md5($data);
    }

    private function readPharAtPath(
        string $path,
        bool   $useIncludePath = false,
        ?StreamInterface $context = null,
        int    $offset = 0,
        ?int   $length = null,
    ): string|false
    {
        unset($useIncludePath, $context);

        if (!$this->pathIsFile($path)) {
            return false;
        }

        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        if (isset($this->runtimeOverlay[$internal])) {
            $raw = $this->runtimeOverlay[$internal];
        } else {
            try {
                $raw = $this->phar[$internal]->getContent();
            } catch (\Throwable) {
                $raw = false;
            }
        }

        if ($raw === false) {
            return false;
        }

        if ($length !== null) {
            return \substr($raw, $offset, $length);
        }
        if ($offset !== 0) {
            return \substr($raw, $offset);
        }

        return $raw;
    }

    private function setAllowWrite(bool $allow = true): void
    {
        $this->allowWrite = $allow;
        if ($allow) {
            \ini_set('phar.readonly', '0');
        }
        if ($this->meta !== null) {
            $this->meta->setAllowWrite($allow);
        }
    }

    private function isWriteAllowed(): bool
    {
        if ($this->allowWrite) {
            return true;
        }

        return $this->meta?->getAllowWrite() ?? false;
    }

    private function canModifyPharArchive(): bool
    {
        if ($this->pharPath === null || $this->pharPath === '') {
            return false;
        }

        if (!$this->isWriteAllowed()) {
            return false;
        }

        if (!\is_file($this->pharPath)) {
            return true;
        }

        return @\is_writable($this->pharPath);
    }

    private function withWritablePhar(callable $mutate): mixed
    {
        if (!$this->canModifyPharArchive()) {
            return false;
        }

        $pharPath = $this->pharPath;
        if ($pharPath === null) {
            return false;
        }

        try {
            return $mutate($this->phar);
        } catch (\PharException) {
            return false;
        }
    }

    private function setAutoSave(bool $auto): void
    {
        $this->autoSave = $auto;
        if ($this->meta !== null) {
            $this->meta->setAutoSave($auto);
        }
    }

    private function getAutoSaveChange(): bool
    {
        if ($this->meta !== null && !$this->meta->getAutoSave()) {
            return false;
        }

        return $this->autoSave;
    }

    private function toInternalPath(string|Path $path): ?string
    {
        if (\is_string($path)) {
            $path = Path::of($path);
        }

        if (!$this->isPathOwn($path)) {
            return null;
        }

        $path = $path->getNormalize(true);
        $mount = $this->mountPath;

        if ($path === $mount || $path === $mount . '/') {
            return '';
        }

        $prefix = $mount . '/';
        if (!\str_starts_with($path, $prefix)) {
            return null;
        }

        return Meta::normInternal(\substr($path, \strlen($prefix)));
    }

    private function normalizePath(string $path): string
    {
        if ($path === '' || !\str_starts_with($path, '/')) {
            return $path;
        }
        $parts = [];
        foreach (\explode('/', $path) as $part) {
            if ($part === '' || $part === '.') {
                continue;
            }
            if ($part === '..') {
                \array_pop($parts);
                continue;
            }
            $parts[] = $part;
        }

        return '/' . \implode('/', $parts);
    }

    private function pathFromInternal(string $internal): string
    {
        if ($internal === '') {
            return $this->mountPath;
        }

        return $this->mountPath . '/' . \ltrim($internal, '/');
    }

    private function getOwn(string $path): array
    {
        $internal = $this->toInternalPath($path);
        if ($internal === null || $this->meta === null) {
            return ['uid' => 0, 'gid' => 0, 'user' => 'root', 'group' => 'root'];
        }

        return $this->meta->getOwn($internal);
    }

    private function put(string $path, string $contents, int $flags = 0): int|false
    {
        if (!$this->isWriteAllowed()) {
            return false;
        }

        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }
        if ($this->pharPath === null) {
            return false;
        }

        if ($this->getAutoSaveChange()) {
            $written = $this->withWritablePhar(static function (\Phar $phar) use ($internal, $contents): bool {
                $phar[$internal] = $contents;
                unset($phar);

                return true;
            });
        } else {
            $written = $this->withWritablePhar(static function (\Phar $phar) use ($internal, $contents): bool {
                $phar[$internal] = $contents;

                return true;
            });
        }
        if ($written === false) {
            return false;
        }

        if ($this->meta !== null) {
            $entry = $this->meta->getEntry($internal);
            if ($entry !== null) {
                $this->meta->recordFile(
                    $internal,
                    (int)($entry['mode'] ?? $this->meta->defaultFileMode()),
                    (int)($entry['uid'] ?? $this->meta->defaultUid()),
                    (int)($entry['gid'] ?? $this->meta->defaultGid()),
                    null,
                    null,
                    \strlen($contents),
                );
            } else {
                $this->meta->recordFile(
                    $internal,
                    $this->meta->defaultFileMode(),
                    $this->meta->defaultUid(),
                    $this->meta->defaultGid(),
                    null,
                    null,
                    \strlen($contents),
                );
            }
        }

        if (!$this->getAutoSaveChange()) {
            $this->runtimeOverlay[$internal] = $contents;
        }

        return \strlen($contents);
    }

    private function unlinkPath(string $path): bool
    {
        if (!$this->isWriteAllowed()) {
            return false;
        }

        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        $entry = $this->meta->getEntry($internal);
        if ($entry === null) {
            return false;
        }

        if (($entry['type'] ?? '') === 'dir') {
            return false;
        }

        $this->meta->removeEntry($internal);
        unset($this->runtimeOverlay[$internal]);

        if (($entry['type'] ?? '') === 'file' && $this->pharPath !== null) {
            $removed = $this->withWritablePhar(static function (\Phar $phar) use ($internal): bool {
                if (!$phar->offsetExists($internal)) {
                    return true;
                }
                unset($phar[$internal]);

                return true;
            });
            if ($removed === false) {
                return false;
            }
        }

        return true;
    }

    private function mkdirAtPath(string $path, int $mode = 0777, bool $recursive = false): bool
    {
        if (!$this->isWriteAllowed() || $this->meta === null) {
            return false;
        }

        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }
        $dirMode = ($mode & 07777) | 040000;
        $create = function (string $dir) use ($dirMode): bool {
            $entry = $this->meta->getEntry($dir);
            if ($entry !== null) {
                return ($entry['type'] ?? '') === 'dir';
            }

            $parent = \dirname($dir);
            if ($parent === '.' || $parent === $dir) {
                $parent = '';
            }
            if ($dir !== '') {
                if ($parent !== '') {
                    $parentEntry = $this->meta->getEntry($parent);
                    if ($parentEntry === null || ($parentEntry['type'] ?? '') !== 'dir') {
                        return false;
                    }
                } else {
                    $rootEntry = $this->meta->getEntry('');
                    if ($rootEntry === null || ($rootEntry['type'] ?? '') !== 'dir') {
                        return false;
                    }
                }
            }

            $this->meta->recordDir(
                $dir,
                $dirMode,
                $this->meta->defaultUid(),
                $this->meta->defaultGid(),
            );

            return true;
        };

        if ($recursive) {
            if (!$create('')) {
                return false;
            }
            if ($internal === '') {
                return true;
            }

            $parts = \explode('/', $internal);
            $build = '';
            foreach ($parts as $part) {
                if ($part === '') {
                    continue;
                }
                $build = $build === '' ? $part : $build . '/' . $part;
                if (!$create($build)) {
                    return false;
                }
            }

            return true;
        }

        return $create($internal);
    }

    private function rmdirAtPath(string $path): bool
    {
        if (!$this->isWriteAllowed() || $this->meta === null) {
            return false;
        }

        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        $entry = $this->meta->getEntry($internal);
        if ($entry === null || ($entry['type'] ?? '') !== 'dir') {
            return false;
        }

        if ($this->meta->hasChildren($internal)) {
            return false;
        }

        $this->meta->removeEntry($internal);

        return true;
    }

    private function symlink(string $target, string $linkPath): bool
    {
        if (!$this->isWriteAllowed() || $this->meta === null) {
            return false;
        }

        $linkInternal = $this->toInternalPath($linkPath);
        if ($linkInternal === null) {
            return false;
        }

        if ($this->meta->getEntry($linkInternal) !== null) {
            return false;
        }

        $targetNorm = $target;
        if (!\str_starts_with($targetNorm, '/') && !\preg_match('#^[a-zA-Z][a-zA-Z0-9+.-]*://#', $targetNorm)) {
            $linkPresent = $linkPath;
            $targetNorm = \rtrim(\dirname($linkPresent), '/') . '/' . \ltrim($targetNorm, '/');
        } else {
            $targetNorm = $this->normalizePath($targetNorm);
        }
        $targetNorm = $this->normalizePath($targetNorm);
        $targetNorm = (string)(\preg_replace('#/+#', '/', $targetNorm) ?? $targetNorm);

        $this->meta->recordLink(
            $linkInternal,
            $targetNorm,
            0777,
            $this->meta->defaultUid(),
            $this->meta->defaultGid(),
        );

        return true;
    }

    private function pathExists(string $path): bool
    {
        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        return $this->meta->getEntry($internal) !== null;
    }

    private function pathIsDir(string $path): bool
    {
        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        $entry = $this->meta->getEntry($internal);
        if ($entry === null) {
            return false;
        }

        return ($entry['type'] ?? '') === 'dir';
    }

    private function pathIsFile(string $path): bool
    {
        $internal = $this->toInternalPath($path);
        if ($internal === null || $internal === '') {
            return false;
        }

        $entry = $this->meta->getEntry($internal);
        if ($entry === null) {
            return false;
        }

        return ($entry['type'] ?? '') === 'file';
    }

    private function isLinkPath(string $path): bool
    {
        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        $entry = $this->meta->getEntry($internal);

        return $entry !== null && ($entry['type'] ?? '') === 'link';
    }

    private function readlinkPath(string $path): string|false
    {
        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        $entry = $this->meta->getEntry($internal);
        if ($entry !== null && ($entry['type'] ?? '') === 'link') {
            $target = (string)($entry['target'] ?? '');

            return $target !== '' ? $this->normalizeReadlinkTarget($target) : false;
        }

        return false;
    }

    private function normalizeReadlinkTarget(string $target): string
    {
        if (\str_starts_with($target, 'phar://')) {
            $rest = \substr($target, 7);
            if (\preg_match('#^/?.*?\.phar(?:/(.*))?$#', $rest, $m) === 1) {
                return $this->pathFromInternal(Meta::normInternal($m[1] ?? ''));
            }
        }
        if (!\str_starts_with($target, '/')) {
            return $target;
        }

        return $this->normalizePath($target);
    }

    private function statPath(string $path): array|false
    {
        if ($this->isLinkPath($path)) {
            $target = $this->readlinkPath($path);
            if ($target === false) {
                return false;
            }

            return $this->statPath($target);
        }

        $internal = $this->toInternalPath($path);
        if ($internal === null) {
            return false;
        }

        $entry = $this->meta->getEntry($internal);
        if ($entry === null) {
            return false;
        }

        return $this->buildStatFromEntry($entry, $path, true);
    }

    private function metaChildNames(string $internalDir): array
    {
        return $this->meta?->childEntryNames($internalDir) ?? [];
    }

    /** @return list<string> */
    private function listChildPaths(string $path): array
    {
        $path = $this->normalizePath($path);
        $internal = $this->toInternalPath($path);
        if ($internal === null || !$this->pathIsDir($path)) {
            return [];
        }

        $paths = [];
        foreach ($this->collectChildNames($internal) as $name) {
            $childInternal = $internal === '' ? $name : $internal . '/' . $name;
            $paths[] = $this->pathFromInternal($childInternal);
        }

        return $paths;
    }

    /** @return list<string> */
    private function collectChildNames(string $internal): array
    {
        $seen = [];
        $names = [];

        foreach ($this->metaChildNames($internal) as $name) {
            if ($name === '' || isset($seen[$name])) {
                continue;
            }
            $seen[$name] = true;
            $names[] = $name;
        }

        return $names;
    }

    private function pharInternalFileSize(string $internal, array $entry): int
    {
        if (isset($this->runtimeOverlay[$internal])) {
            return \strlen($this->runtimeOverlay[$internal]);
        }

        if (isset($entry['size'])) {
            return (int) $entry['size'];
        }

        if (!$this->phar->offsetExists($internal)) {
            return 0;
        }

        try {
            $content = $this->phar[$internal]->getContent();

            return \is_string($content) ? \strlen($content) : 0;
        } catch (\Throwable) {
            return 0;
        }
    }

    private function buildStatFromEntry(array $entry, string $path, bool $followLink): array|false
    {
        $type = (string)($entry['type'] ?? 'file');
        if ($type === 'link' && $followLink) {
            $target = (string)($entry['target'] ?? '');

            return $target !== '' ? $this->statPath($target) : false;
        }

        $mode = (int)($entry['mode'] ?? 0644);
        $mode = match ($type) {
            'dir' => ($mode & 07777) | 040000,
            'link' => ($mode & 07777) | 0120000,
            default => $mode & 07777,
        };
        $own = $this->getOwn($path);
        $now = \time();
        $internal = $this->toInternalPath($path);
        $size = 0;
        if ($type === 'file' && $internal !== null) {
            $size = $this->pharInternalFileSize($internal, $entry);
        }

        return [
            0 => 0,
            'dev' => 0,
            1 => 0,
            'ino' => 0,
            2 => $mode,
            'mode' => $mode,
            3 => 1,
            'nlink' => 1,
            4 => $own['uid'],
            'uid' => $own['uid'],
            5 => $own['gid'],
            'gid' => $own['gid'],
            6 => 0,
            'rdev' => 0,
            7 => $size,
            'size' => $size,
            8 => $now,
            'atime' => $now,
            9 => $now,
            'mtime' => $now,
            10 => $now,
            'ctime' => $now,
            11 => -1,
            'blksize' => -1,
            12 => -1,
            'blocks' => -1,
        ];
    }

}
