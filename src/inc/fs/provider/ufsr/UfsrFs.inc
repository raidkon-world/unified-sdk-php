<?php
declare(strict_types=1);

namespace raidkon\unified\fs\provider\ufsr;

use raidkon\unified\exceptions\fs\NotFoundException;
use raidkon\unified\fs\DirOption;
use raidkon\unified\fs\HashOption;
use raidkon\unified\fs\OpenOption;
use raidkon\unified\fs\ReadOption;
use raidkon\unified\fs\WriteOption;
use raidkon\unified\fs\interfaces\DirOptionInterface;
use raidkon\unified\fs\interfaces\EntityInfoInterface;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\interfaces\HashOptionInterface;
use raidkon\unified\fs\interfaces\OpenOptionInterface;
use raidkon\unified\fs\interfaces\PathIteratorInterface;
use raidkon\unified\fs\interfaces\ReadOptionInterface;
use raidkon\unified\fs\interfaces\RegistryFilesInterface;
use raidkon\unified\fs\interfaces\WriteMode;
use raidkon\unified\fs\interfaces\WriteOptionInterface;
use raidkon\unified\fs\iterators\ListIterator;
use raidkon\unified\fs\Path;
use raidkon\unified\stream\interfaces\StreamInterface;

/**
 * UFSR 0.0.1 — один файл app.ufsr, mmap/pread, без RAM-кэшей (§ Политика RAM).
 */
final class UfsrFs implements FsInterface
{
	public const PACK_MOUNT = Constants::PACK_MOUNT;

	private Superblock $superblock;
	private ClustersBlock $clusters;
	private bool $indexTrusted = true;
	private ?PackSession $packSession = null;

	public function __construct(
		private readonly Image $image,
		private readonly string $mountPath,
		private readonly bool $allowWrite,
	) {
		$this->bootstrap();
	}

	public static function fromFile(
		string $path,
		string $mount = self::PACK_MOUNT,
		bool $allowWrite = false,
	): self {
		return new self(new Image($path, $allowWrite), $mount, $allowWrite);
	}

	public function getRootDir(): string
	{
		return $this->mountPath;
	}

	public function isOwn(string $path): bool
	{
		$canonical = Path::absolute($path);
		$mount = \rtrim($this->mountPath, '/');

		return $canonical === $mount || \str_starts_with($canonical, $mount . '/');
	}

	public function entities(string $path): PathIteratorInterface
	{
		$this->assertOwnPath($path);
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return new ListIterator([]);
		}
		$entry = $this->resolve($internal);
		if ($entry === null || !$entry->isDir()) {
			return new ListIterator([]);
		}
		$children = [];
		DirectoryReader::eachChild($this->image, $this->clusters, $entry->contentOffset, static function (ChildRecord $child) use (&$children): void {
			$children[] = $child->name;
		});
		$paths = [];
		foreach ($children as $name) {
			$paths[] = InternalPath::fromInternal($this->mountPath, InternalPath::join($internal, $name));
		}

		return new ListIterator($paths);
	}

	public function clearCache(?string $path): void
	{
		// § Политика RAM — нечего сбрасывать.
	}

	public function getInfo(string $path): EntityInfoInterface
	{
		$entry = $this->resolvePath($path);

		return $this->entityInfoFor($path, $entry);
	}

	public function getContent(string $path, ?ReadOptionInterface $option = null): ?string
	{
		$this->assertOwnPath($path);
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$entry = $this->resolve($internal);
		if ($entry === null || $entry->isDir()) {
			return null;
		}
		if ($entry->isSymlink()) {
			return PayloadReader::read($this->image, $this->clusters, $entry->contentOffset, $entry->size);
		}

		return PayloadReader::read($this->image, $this->clusters, $entry->contentOffset, $entry->size);
	}

	public function putContent(string $path, string $data, ?WriteOptionInterface $option = null): ?int
	{
		if (!$this->allowWrite) {
			return null;
		}
		$this->assertOwnPath($path);
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$option ??= new WriteOption();
		if ($option->getMode() === WriteMode::Append) {
			$entry = $this->resolve($internal);
			if ($entry !== null && ($entry->isFile() || $entry->isSymlink())) {
				$existing = PayloadReader::read($this->image, $this->clusters, $entry->contentOffset, $entry->size);
				$data = $existing . $data;
			}
		}
		if ($this->packSession?->isActive() === true) {
			$this->packSession->stage($internal, $data);

			return \strlen($data);
		}

		return $this->putContentInternal($internal, $data);
	}

	public function open(string $path, string $mode, ?OpenOptionInterface $option = null): ?StreamInterface
	{
		$this->assertOwnPath($path);
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$entry = $this->resolve($internal);
		if ($entry !== null && $entry->isDir()) {
			return null;
		}
		$persist = $this->allowWrite
			? fn (string $payload): bool => $this->putContent($path, $payload) !== null
			: null;
		$persistAppend = $persist !== null
			? fn (string $chunk): bool => $this->appendContent($path, $chunk) !== null
			: null;

		if (ContentStream::isReadOnlyMode($mode) || !$this->allowWrite) {
			if ($entry === null) {
				return null;
			}
			$readRange = fn (int $offset, int $length): string => PayloadReader::readRange(
				$this->image,
				$this->clusters,
				$entry->contentOffset,
				$entry->size,
				$offset,
				$length,
			);

			return ContentStream::readOnly($entry->size, $readRange, $mode, $path);
		}

		if (ContentStream::modeTruncatesOnOpen($mode)) {
			return ContentStream::of('', $mode, $path, $persist);
		}

		if ($entry === null) {
			if (!$this->ensureParentDirs($internal)) {
				return null;
			}
			$readEmpty = static fn (int $offset, int $length): string => '';

			return ContentStream::readWrite(0, $readEmpty, $mode, $path, $persist, $persistAppend);
		}

		$readRange = fn (int $offset, int $length): string => PayloadReader::readRange(
			$this->image,
			$this->clusters,
			$entry->contentOffset,
			$entry->size,
			$offset,
			$length,
		);

		return ContentStream::readWrite($entry->size, $readRange, $mode, $path, $persist, $persistAppend);
	}

	public function hash(string $path, string $algorithm, ?HashOptionInterface $option = null): ?string
	{
		$content = $this->getContent($path);
		if ($content === null) {
			return null;
		}

		return \hash($algorithm, $content);
	}

	public function setChmod(string $path, int $permissions): ?bool
	{
		return $this->mutateAttr($path, mode: $permissions & 0o7777);
	}

	public function setChown(string $path, int|string $user): ?bool
	{
		if (!\is_int($user)) {
			return false;
		}

		return $this->mutateAttr($path, uid: $user);
	}

	public function setChgrp(string $path, int|string $group): ?bool
	{
		if (!\is_int($group)) {
			return false;
		}

		return $this->mutateAttr($path, gid: $group);
	}

	public function touch(string $path, ?int $mtime = null, ?int $atime = null): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$mtimeNs = $mtime ?? \time();
		$atimeNs = $atime ?? $mtime ?? \time();
		$entry = $this->resolve($internal);
		if ($entry === null) {
			if (!$this->ensureParentDirs($internal)) {
				return false;
			}

			return $this->putContentInternal($internal, '') !== null
				? $this->mutateAttr($path, mtime: $mtimeNs, atime: $atimeNs)
				: false;
		}

		return $this->mutateAttr($path, mtime: $mtimeNs, atime: $atimeNs);
	}

	public function unlink(string $path, ?StreamInterface $context = null): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$entry = $this->resolve($internal);
		if ($entry === null || $entry->isDir()) {
			return null;
		}
		try {
			$this->mutator()->deleteEntry($internal, $entry);
			$this->afterMutation();

			return true;
		} catch (\Throwable) {
			return false;
		}
	}

	public function mkdir(string $path, ?DirOptionInterface $option = null): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$option ??= new DirOption();
		try {
			$this->mutator()->ensureDirectory(
				$internal,
				($option->getPermissions() ?? 0o755) & 0o7777,
				0,
				0,
				$option->isRecursive(),
			);
			$this->afterMutation();
			$existing = $this->resolve($internal);
			if ($existing !== null && $existing->isDir()) {
				return true;
			}

			return false;
		} catch (\Throwable) {
			return false;
		}
	}

	public function rmdir(string $path, ?StreamInterface $context = null): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		$internal = $this->toInternal($path);
		if ($internal === null || $internal === '') {
			return null;
		}
		$entry = $this->resolve($internal);
		if ($entry === null || !$entry->isDir()) {
			return null;
		}
		try {
			$this->mutator()->deleteEntry($internal, $entry);
			$this->afterMutation();

			return true;
		} catch (\RuntimeException $e) {
			if (\str_contains($e->getMessage(), 'ENOTEMPTY')) {
				return false;
			}

			return false;
		}
	}

	public function renameTo(string $path, string $destination, ?StreamInterface $context = null): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		$srcInternal = $this->toInternal($path);
		$dstInternal = $this->toInternal($destination);
		if ($srcInternal === null || $dstInternal === null) {
			return null;
		}
		if ($srcInternal === $dstInternal) {
			return true;
		}
		$src = $this->resolve($srcInternal);
		if ($src === null) {
			return null;
		}
		$dst = $this->resolve($dstInternal);
		if ($dst !== null) {
			if ($dst->isDir()) {
				return false;
			}
			if ($this->unlink($destination, $context) !== true) {
				return false;
			}
		}
		if ($src->isDir()) {
			if ($this->mkdir($destination, new DirOption(recursive: false)) !== true) {
				return false;
			}
		} elseif ($src->isSymlink()) {
			$target = PayloadReader::read($this->image, $this->clusters, $src->contentOffset, $src->size);
			if ($this->symlinkTo($destination, $target) !== true) {
				return false;
			}
		} else {
			$content = PayloadReader::read($this->image, $this->clusters, $src->contentOffset, $src->size);
			if ($this->putContent($destination, $content) === null) {
				return false;
			}
			$this->mutateAttr($destination, mode: $src->mode, uid: $src->uid, gid: $src->gid);
		}
		if ($src->isDir()) {
			if ($this->rmdir($path, $context) !== true) {
				return false;
			}
		} elseif ($this->unlink($path, $context) !== true) {
			return false;
		}

		return true;
	}

	public function copyTo(string $path, string $destination, ?StreamInterface $context = null): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		$srcInternal = $this->toInternal($path);
		$dstInternal = $this->toInternal($destination);
		if ($srcInternal === null || $dstInternal === null) {
			return null;
		}
		$src = $this->resolve($srcInternal);
		if ($src === null) {
			return null;
		}
		if ($src->isDir()) {
			return $this->mkdir($destination, new DirOption(recursive: false));
		}
		if ($src->isSymlink()) {
			$target = PayloadReader::read($this->image, $this->clusters, $src->contentOffset, $src->size);

			return $this->symlinkTo($destination, $target);
		}
		$content = PayloadReader::read($this->image, $this->clusters, $src->contentOffset, $src->size);
		$dst = $this->resolve($dstInternal);
		if ($dst !== null && !$dst->isFile()) {
			return false;
		}

		return $this->putContent($destination, $content) !== null;
	}

	public function linkTo(string $path, string $link, ?StreamInterface $context = null): ?bool
	{
		return false;
	}

	public function symlinkTo(string $path, string $target): ?bool
	{
		if (!$this->allowWrite) {
			return null;
		}
		if ($target === '') {
			return false;
		}
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		if ($this->resolve($internal) !== null) {
			return false;
		}
		if (!$this->ensureParentDirs($internal)) {
			return false;
		}
		try {
			$this->mutator()->createEntry($internal, Constants::CHILD_TYPE_SYMLINK, 0o777, 0, 0, $target);
			$this->afterMutation();

			return true;
		} catch (\Throwable) {
			return false;
		}
	}

	public function realpath(string $path): ?string
	{
		if (!$this->isOwn($path)) {
			return null;
		}
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}

		return $this->resolve($internal) !== null
			? InternalPath::fromInternal($this->mountPath, $internal)
			: null;
	}

	public function isUpload(string $path): bool
	{
		return false;
	}

	public function moveUpload(string $from, string $to): bool
	{
		return false;
	}

	public function diskFreeSpace(?string $path): float|false
	{
		if ($path !== null && !$this->isOwn($path)) {
			return false;
		}
		try {
			$this->maybeRefreshSize();

			return (float) FreeRangeList::totalFreeBytes($this->image, $this->clusters, $this->superblock);
		} catch (\Throwable) {
			return false;
		}
	}

	public function diskTotalSpace(?string $path): float|false
	{
		if ($path !== null && !$this->isOwn($path)) {
			return false;
		}
		try {
			$this->maybeRefreshSize();

			return (float) $this->superblock->size;
		} catch (\Throwable) {
			return false;
		}
	}

	public function isBuffering(): bool
	{
		return $this->packSession?->isActive() === true;
	}

	public function startBuffering(): void
	{
		if ($this->packSession?->isActive() === true) {
			return;
		}
		$this->packSession = new PackSession(true);
	}

	public function stopBuffering(): void
	{
		if ($this->packSession === null || !$this->packSession->isActive()) {
			return;
		}
		$session = $this->packSession;
		$this->packSession = null;
		foreach ($session->sortedPaths() as $internal) {
			$this->putContentInternal($internal, $session->take($internal));
		}
		$session->close();
	}

	public function initRegistryFiles(RegistryFilesInterface $registry): void
	{
		if (!$this->allowWrite) {
			throw new \RuntimeException('registry init requires write');
		}
		$this->superblock = ImagePacker::pack($this->image, $registry);
		$this->clusters = ClustersBlock::fromImage($this->image, $this->superblock);
		$this->indexTrusted = true;
	}

	private function bootstrap(): void
	{
		if ($this->image->size() < Constants::SUPERBLOCK_SIZE) {
			if (!$this->allowWrite) {
				throw new \RuntimeException('UFSR image missing');
			}

			return;
		}
		$this->reloadLayout();
	}

	private function reloadLayout(): void
	{
		$this->superblock = Superblock::read($this->image);
		$this->clusters = ClustersBlock::fromImage($this->image, $this->superblock);
	}

	private function resolve(string $internal): ?ResolvedEntry
	{
		$this->maybeRefreshSize();
		$trusted = $this->indexTrusted;
		$entry = PathResolver::resolve(
			$this->image,
			$this->superblock,
			$this->clusters,
			$internal,
			$trusted,
			$this->allowWrite,
		);
		$this->indexTrusted = $trusted;
		if (!$this->indexTrusted) {
			$this->superblock = Superblock::read($this->image);
		}
		if ($entry !== null && $entry->isSymlink() && $entry->symlinkTarget === null) {
			$target = PayloadReader::read($this->image, $this->clusters, $entry->contentOffset, $entry->size);

			return new ResolvedEntry(
				$entry->internalPath,
				$entry->type,
				$entry->mode,
				$entry->uid,
				$entry->gid,
				$entry->atime,
				$entry->mtime,
				$entry->ctime,
				$entry->size,
				$entry->contentOffset,
				$entry->parentPageOffset,
				$entry->childOffset,
				$target,
			);
		}

		return $entry;
	}

	private function resolvePath(string $path): ResolvedEntry
	{
		$this->assertOwnPath($path);
		$internal = $this->toInternal($path);
		if ($internal === null) {
			throw new NotFoundException();
		}
		$entry = $this->resolve($internal);
		if ($entry === null) {
			throw new NotFoundException();
		}

		return $entry;
	}

	private function entityInfoFor(string $path, ResolvedEntry $entry): EntityInfoInterface
	{
		return new EntityInfo(Path::of($path), $entry, $entry->symlinkTarget, $this->allowWrite);
	}

	private function maybeRefreshSize(): void
	{
		$size = $this->image->refreshSize();
		if ($size !== $this->superblock->size) {
			$this->superblock = $this->superblock->withSize($size);
		}
	}

	private function toInternal(string $path): ?string
	{
		if (!$this->isOwn($path)) {
			return null;
		}

		return InternalPath::toInternal($this->mountPath, Path::absolute($path));
	}

	private function assertOwnPath(string $path): void
	{
		if (!$this->isOwn($path)) {
			throw new NotFoundException();
		}
	}

	private function mutator(): ImageMutator
	{
		return new ImageMutator($this->image, $this->superblock, $this->clusters);
	}

	private function afterMutation(): void
	{
		$this->image->sync();
		$this->reloadLayout();
		$this->indexTrusted = true;
	}

	private function putContentInternal(string $internal, string $data): ?int
	{
		$entry = $this->resolve($internal);
		if ($entry !== null && $entry->isDir()) {
			return null;
		}
		try {
			if ($entry === null) {
				if (!$this->ensureParentDirs($internal)) {
					return null;
				}
				$this->mutator()->createEntry($internal, Constants::CHILD_TYPE_FILE, 0o644, 0, 0, $data);
			} else {
				$this->mutator()->writeFileContent($internal, $entry, $data);
			}
			$this->afterMutation();

			return \strlen($data);
		} catch (\Throwable $e) {
			if ((int) (getenv('ZETEP_UFSR_DEBUG') ?: 0) !== 0) {
				throw $e;
			}

			return null;
		}
	}

	private function appendContent(string $path, string $chunk): ?int
	{
		if ($chunk === '') {
			return 0;
		}

		return $this->putContent($path, $chunk, new WriteOption(mode: WriteMode::Append));
	}

	private function mutateAttr(
		string $path,
		?int $mode = null,
		?int $uid = null,
		?int $gid = null,
		?int $mtime = null,
		?int $atime = null,
	): ?bool {
		if (!$this->allowWrite) {
			return null;
		}
		$internal = $this->toInternal($path);
		if ($internal === null) {
			return null;
		}
		$entry = $this->resolve($internal);
		if ($entry === null) {
			return null;
		}
		try {
			$this->mutator()->mutateMetadata($entry, $mode, $uid, $gid, $mtime, $atime);
			$this->afterMutation();

			return true;
		} catch (\Throwable) {
			return false;
		}
	}

	private function ensureParentDirs(string $internal): bool
	{
		$parent = InternalPath::dirname($internal);
		if ($parent === '' || $parent === $internal) {
			return true;
		}
		if ($this->resolve($parent) !== null) {
			return true;
		}
		$parentPath = InternalPath::fromInternal($this->mountPath, $parent);

		return $this->mkdir($parentPath, new DirOption(recursive: true)) === true;
	}
}
