<?php
declare(strict_types=1);

namespace raidkon\unified\polyfill\fs;

use raidkon\unified\exceptions\fs\Exception as FsException;
use raidkon\unified\exceptions\fs\OperationException;
use raidkon\unified\exceptions\Rule;
use raidkon\unified\exceptions\RuntimeException;
use raidkon\unified\fs\AliasRegistry;
use raidkon\unified\fs\Finder;
use raidkon\unified\fs\FinderOption;
use raidkon\unified\fs\interfaces\FsInterface;
use raidkon\unified\fs\FsRegistry;
use raidkon\unified\fs\DirOption;
use raidkon\unified\fs\IteratorOption;
use raidkon\unified\fs\iterators\EntitiesIterator;
use raidkon\unified\fs\HashOption;
use raidkon\unified\fs\OpenOption;
use raidkon\unified\fs\ReadOption;
use raidkon\unified\fs\WriteOption;
use raidkon\unified\fs\interfaces\DirOptionInterface;
use raidkon\unified\fs\interfaces\HashOptionInterface;
use raidkon\unified\fs\interfaces\OpenOptionInterface;
use raidkon\unified\fs\interfaces\ReadOptionInterface;
use raidkon\unified\fs\interfaces\StatInfoInterface;
use raidkon\unified\fs\Path;
use raidkon\unified\fs\interfaces\EntityInterface;
use raidkon\unified\fs\interfaces\PathInterface;
use raidkon\unified\fs\interfaces\PathType;
use raidkon\unified\fs\interfaces\WriteMode;
use raidkon\unified\polyfill\stream\DirectoryProxyStream;
use raidkon\unified\polyfill\stream\EntityDirectoryStream;

use function raidkon\unified\polyfill\stream\toResource;

final class InvokeMeta
{
	public const DISPATCH_START = 'start';
	public const DISPATCH_MERGE = 'merge';

	public const KIND_PATH = 'path';
	public const KIND_PATTERN = 'pattern';

	/** @var array<string, array{dispatch: string, path_slots: list<int>, kinds: array<int, string>}> */
	private const META = [
		'glob' => ['dispatch' => self::DISPATCH_MERGE, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATTERN]],
		'realpath' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
		'scandir' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
		'is_file' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
		'is_dir' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
		'file_exists' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
		'chdir' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
		'getcwd' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [], 'kinds' => []],
		'pathinfo' => ['dispatch' => self::DISPATCH_START, 'path_slots' => [0], 'kinds' => [0 => self::KIND_PATH]],
	];

	/** vcwd для mount-путей обрабатывается через единый FS-dispatch. */
	private const NATIVE_CWD = ['chdir', 'getcwd'];

    /**
     * Точка входа polyfill-функций из func.inc (ранее C RAIDKON_UNIFIED_FS_FE).
     *
     * @param list<mixed> $args
     */
    public static function forward(string $internal, array $args, bool $falsyPathReturnsFalse = false): mixed
    {
		$args = self::materializeArgs($args);

		if ($falsyPathReturnsFalse && \array_key_exists(0, $args) && ($args[0] === false || $args[0] === null)) {
            return false;
        }

        return self::dispatch($internal, $args);
    }

	/**
	 * Копия invoke-args: отдельный массив + отвязка строк ext (XMLWriter::outputMemory и т.п.).
	 * Literal call-site `[$path, $writer->outputMemory()]` нельзя прокидывать в dispatch как есть.
	 *
	 * @param array<int|string, mixed> $args
	 * @return array<int|string, mixed>
	 */
	private static function materializeArgs(array $args): array
	{
		$packed = [];
		foreach ($args as $key => $value) {
			if (\is_string($value)) {
				$packed[$key] = \str_repeat('', 0) . $value;
				continue;
			}

			$packed[$key] = $value;
		}

		return $packed;
	}

	/** @return array{dispatch: string, path_slots: list<int>, kinds: array<int, string>}|null */
	private static function get(string $func): ?array
	{
		$func = \strtolower(\ltrim($func, '\\'));

		return self::META[$func] ?? self::defaultPrimaryMeta($func);
	}

	/** @param list<mixed> $args */
	private static function invokePhpInternal(string $funcName, array $args): mixed
	{
		if (\function_exists('raidkon_unified_fs_native')) {
			return \raidkon_unified_fs_native($funcName, $args);
		}

		$global = '\\' . \ltrim($funcName, '\\');

		return (new \ReflectionFunction($global))->invokeArgs($args);
	}

	private static function isNativeCwd(string $func): bool
	{
		return \in_array(\strtolower($func), self::NATIVE_CWD, true);
	}

	private static function isStreamWrapperPath(string $path): bool
	{
		return $path !== '' && \preg_match('#^[a-zA-Z][a-zA-Z0-9+.-]*://#', $path) === 1;
	}

	/** @param list<mixed> $args */
	private static function argsUseStreamWrapper(string $funcName, array $args): bool
	{
		$meta = self::get($funcName);
		if ($meta === null) {
			return false;
		}

		foreach ($meta['path_slots'] as $slot) {
			if (($meta['kinds'][$slot] ?? self::KIND_PATH) !== self::KIND_PATH) {
				continue;
			}

			$path = $args[$slot] ?? null;
			if (\is_string($path) && $path !== '' && self::isStreamWrapperPath($path)) {
				return true;
			}
		}

		return false;
	}

	/** @return array{dispatch: string, path_slots: list<int>, kinds: array<int, string>}|null */
	private static function defaultPrimaryMeta(string $func): ?array
	{
		$twoPath = ['copy', 'rename', 'link', 'symlink'];
		if (\in_array($func, $twoPath, true)) {
			return [
				'dispatch' => self::DISPATCH_START,
				'path_slots' => [0, 1],
				'kinds' => [0 => self::KIND_PATH, 1 => self::KIND_PATH],
			];
		}

		return [
			'dispatch' => self::DISPATCH_START,
			'path_slots' => [0],
			'kinds' => [0 => self::KIND_PATH],
		];
	}

	/**
	 * Первый path-аргумент вызова (для resolve handler / dispatch).
	 *
	 * @param list<mixed> $args
	 */
	private static function getSourcePath(string $funcName, array $args): string|false
	{
		if ($funcName === 'symlink' || $funcName === 'link') {
			$path = $args[1] ?? null;

			return \is_string($path) && $path !== '' ? $path : false;
		}

		if ($funcName === 'getcwd' || $funcName === 'readdir' || $funcName === 'closedir' || $funcName === 'rewinddir') {
			return false;
		}

		$meta = self::get($funcName);
		if ($meta === null || $meta['path_slots'] === []) {
			return false;
		}

		foreach ($meta['path_slots'] as $slot) {
			$kind = $meta['kinds'][$slot] ?? self::KIND_PATH;
			if ($kind !== self::KIND_PATH) {
				continue;
			}

			$path = $args[$slot] ?? null;

			return \is_string($path) && $path !== '' ? $path : false;
		}

		return false;
	}

	/**
	 * Нет валидного source path — результат как у нативного PHP при ошибке (без throw).
	 *
	 * @see https://www.php.net/manual/en/ref.fileinfo.php и смежные разделы
	 */
	private static function getFallbackResult(string $funcName): mixed
	{
		return match (\strtolower(\ltrim($funcName, '\\'))) {
			// void
			'clearstatcache', 'fclose', 'closedir', 'rewinddir' => null,

			// int|false → false; отдельные коды ошибки
			'fseek' => -1,
			'linkinfo' => false,

			// glob: false = ошибка; [] = нет совпадений
			'glob' => false,

			// bool: is_*, chdir, mkdir, rmdir, unlink, rename, touch, chmod, chown, chgrp,
			// copy, link, symlink, move_uploaded_file, flock, fflush, ftruncate, fdatasync,
			// feof, opendir, is_uploaded_file
			// int|false: readfile, file_put_contents, fwrite, fputs, fpassthru, fprintf,
			// fputcsv, stream_copy_to_stream, filesize, filemtime, fileatime, filectime,
			// fileperms, fileowner, filegroup, fileinode, disk_free_space, diskfreespace,
			// disk_total_space
			// string|false: file_get_contents, fread, fgets, fgetc, fgetcsv, fscanf,
			// realpath, readlink, readdir, stream_get_line, stream_get_contents,
			// mime_content_type, tempnam, highlight_file, show_source
			// array|false: file, scandir, stat, lstat, pathinfo, fstat, stream_get_meta_data
			// resource|false: fopen, dir, tmpfile
			// ftell, umask → false / 0
			'ftell' => false,
			'umask' => 0,

			default => false,
		};
	}


	private static function phpBool(?bool $value): bool
	{
		return $value === true;
	}

	private static function phpOrFalse(mixed $value): mixed
	{
		return $value ?? false;
	}

	private static function pathTypeToPhp(?PathType $type): string|false
	{
		if ($type === null) {
			return false;
		}

		return match ($type) {
			PathType::File => 'file',
			PathType::Dir => 'dir',
			PathType::Link => 'link',
			PathType::Fifo => 'fifo',
			PathType::Char => 'char',
			PathType::Block => 'block',
			PathType::Socket => 'socket',
			default => 'unknown',
		};
	}

	/** @param list<mixed> $args */
	private static function pathArg(array $args, string $path, int $slot = 0): array
	{
		$forward = $args;
		$forward[$slot] = $path;

		return $forward;
	}

	/** @param list<mixed> $args */
	private static function readOptionFromArgs(array $args): ReadOption
	{
		return new ReadOption(
			useIncludePath: (bool) ($args[1] ?? false),
			context: (isset($args[2]) && $args[2] instanceof StreamInterface) ? $args[2] : null,
			offset: (int) ($args[3] ?? 0),
			length: isset($args[4]) ? (int) $args[4] : null,
		);
	}

	/** @param list<mixed> $args */
	private static function writeOptionFromArgs(array $args): WriteOption
	{
		$flags = (int) ($args[2] ?? 0);

		return new WriteOption(
			mode: ($flags & \FILE_APPEND) !== 0 ? WriteMode::Append : WriteMode::Replace,
			lock: \defined('LOCK_EX') && ($flags & \LOCK_EX) !== 0,
			context: (isset($args[3]) && $args[3] instanceof StreamInterface) ? $args[3] : null,
		);
	}

	private static function dispatchFileGetContents(EntityInterface $entity, array $args): string|false
	{
		$option = self::readOptionFromArgs($args);
		$content = $entity->getContent($option);
		if ($content === null) {
			return false;
		}

		if ($option->offset > 0 || $option->length !== null) {
			$content = $option->length !== null
				? \substr($content, $option->offset, $option->length)
				: \substr($content, $option->offset);
		}

		return $content;
	}

	/** ISSUE-013: stream resource must be read, not cast to "Resource id #N". */
	private static function filePutContentsPayload(mixed $data): string
	{
		if (\is_string($data)) {
			return $data;
		}
		if (\is_resource($data)) {
			$contents = \stream_get_contents($data);

			return $contents === false ? '' : $contents;
		}

		return (string) $data;
	}

	/** @param list<mixed> $args */
	private static function dispatchFilePutContents(EntityInterface $entity, array $args): int|false
	{
		$data = self::filePutContentsPayload($args[1] ?? '');
		$written = self::phpOrFalse($entity->putContent($data, self::writeOptionFromArgs($args)));
		if ($written !== false) {
			self::invalidateStatCache($entity->getPath()->getPath());
		}

		return $written;
	}

	/** @param list<mixed> $args */
	private static function dispatchReadfile(EntityInterface $entity, array $args): int|false
	{
		$content = $entity->getContent(self::readOptionFromArgs($args));
		if ($content === null) {
			return false;
		}

		echo $content;

		return \strlen($content);
	}

	/** @param list<mixed> $args */
	private static function dispatchHighlightFile(EntityInterface $entity, array $args): string|bool
	{
		$content = $entity->getContent();
		if ($content === null) {
			return false;
		}

		if ((bool) ($args[1] ?? false)) {
			return $content;
		}

		echo $content;

		return true;
	}

	/** @param list<mixed> $args */
	private static function dispatchTempnam(EntityInterface $entity, PathInterface $entityPath, array $args): string|false
	{
		if (!$entity->isDir() || !$entity->isWritable()) {
			return false;
		}

		$prefix = \substr((string) ($args[1] ?? 'tmp'), 0, 63);
		$dirPath = $entityPath->getPath();

		for ($attempt = 0; $attempt < 100; $attempt++) {
			$candidatePath = Path::normalize($dirPath . '/' . $prefix . \bin2hex(\random_bytes(8)));

			try {
				$candidate = Path::of($candidatePath)->entity();
			} catch (FsException $e) {
				if (Rule::isMuted(Rule::FS)) {
					return false;
				}

				throw $e;
			}

			if ($candidate->exists()) {
				continue;
			}

			if ($candidate->putContent('') !== null) {
				return $candidatePath;
			}
		}

		return false;
	}

	/** @param list<mixed> $args */
	private static function dispatchFopen(EntityInterface $entity, array $args): mixed
	{
		$mode = (string) ($args[1] ?? 'r');
		$handle = $entity->open($mode, new OpenOption(
			useIncludePath: (bool) ($args[2] ?? false),
			context: $args[3] instanceof StreamInterface ? $args[3] : null,
		));

		if ($handle === null) {
			return false;
		}

		return toResource($handle);
	}

	/** @param list<mixed> $args */
	private static function resolvePathArg(string $funcName, array $args, int $slot): string|false
	{
		$raw = $args[$slot] ?? null;
		if (!\is_string($raw) || $raw === '') {
			return false;
		}

		$cwd = \getcwd();
		$meta = self::get($funcName);
		$normalized = $meta !== null
			? self::normalizeArgs($args, $cwd, $meta['path_slots'], $meta['kinds'])
			: $args;
		$resolved = $normalized[$slot] ?? $raw;
		if (!\is_string($resolved) || $resolved === '') {
			return false;
		}

		return Path::absolute($resolved);
	}

	/** @param list<mixed> $args */
	private static function resolveEntityAt(string $funcName, array $args, int $slot): ?EntityInterface
	{
		$path = self::resolvePathArg($funcName, $args, $slot);
		if ($path === false) {
			return null;
		}

		try {
			return Path::of($path)->entity();
		} catch (FsException $e) {
			if (Rule::isMuted(Rule::FS)) {
				return null;
			}
			throw $e;
		}
	}

	/** @return array<string, int>|false */
	private static function statToPhp(?StatInfoInterface $stat): array|false
	{
		return $stat !== null ? statInfoToArray($stat) : false;
	}

	/** @param list<mixed> $args */
	private static function fileFromEntity(EntityInterface $entity, array $args): array|false
	{
		$content = $entity->getContent();
		if ($content === null) {
			return false;
		}

		$flags = (int) ($args[1] ?? 0);
		if ($content === '') {
			return ($flags & \FILE_SKIP_EMPTY_LINES) !== 0 ? [] : [''];
		}

		$eol = \str_contains($content, "\r\n") ? "\r\n" : "\n";
		$lines = \explode($eol, $content);
		if (($flags & \FILE_IGNORE_NEW_LINES) !== 0) {
			$lines = \array_map(static fn (string $line): string => \rtrim($line, "\r"), $lines);
		}
		if (($flags & \FILE_SKIP_EMPTY_LINES) !== 0) {
			$lines = \array_values(\array_filter($lines, static fn (string $line): bool => $line !== ''));
		}

		return $lines;
	}

	/** @param list<mixed> $args @return list<string>|false */
	private static function scandirFromPath(PathInterface $path, array $args): array|false
	{
		if (!$path->entity()->isDir()) {
			return false;
		}

		$pathObj = $path instanceof Path ? $path : Path::of($path->getPath());
		$names = ['.', '..'];
		foreach ($pathObj->entities() as $entity) {
			$names[] = $entity->basename();
		}

		$sortOrder = (int) ($args[1] ?? 0);
		$tail = \array_slice($names, 2);
		if (\defined('SCANDIR_SORT_ASCENDING') && $sortOrder === \SCANDIR_SORT_ASCENDING) {
			\sort($tail, \SORT_STRING);
		} elseif (\defined('SCANDIR_SORT_DESCENDING') && $sortOrder === \SCANDIR_SORT_DESCENDING) {
			\rsort($tail, \SORT_STRING);
		} elseif (!\defined('SCANDIR_SORT_NONE') || $sortOrder !== \SCANDIR_SORT_NONE) {
			\sort($tail, \SORT_STRING);
		}

		return \array_merge(['.', '..'], $tail);
	}

	/** @param list<mixed> $args */
	private static function dispatchPathinfo(PathInterface $path, array $args): array|string
	{
		$flags = (int) ($args[1] ?? \PATHINFO_ALL);
		$info = $path->getInfo();
		$dirname = $info->getDirname() ?? '';
		$basename = $info->getBasename() ?? '';
		$extension = $info->getExtension() ?? '';
		$filename = $info->getFilename() ?? $basename;

		return match ($flags) {
			\PATHINFO_DIRNAME => $dirname,
			\PATHINFO_BASENAME => $basename,
			\PATHINFO_EXTENSION => $extension,
			\PATHINFO_FILENAME => $filename,
			default => [
				'dirname' => $dirname,
				'basename' => $basename,
				'extension' => $extension,
				'filename' => $filename,
			],
		};
	}

	/** @return \resource|false */
	private static function dispatchOpendir(EntityInterface $entity, PathInterface $entityPath): mixed
	{
		if (!$entity->isDir()) {
			return false;
		}

		try {
			return toResource(DirectoryProxyStream::of(new EntityDirectoryStream($entityPath)));
		} catch (\Throwable) {
			return false;
		}
	}

	private static function dispatchDir(EntityInterface $entity, PathInterface $entityPath): Directory|false
	{
		if (!$entity->isDir()) {
			return false;
		}

		try {
			return new Directory($entityPath->getPath());
		} catch (\Throwable) {
			return false;
		}
	}

	private static function dispatchFilesize(EntityInterface $entity): int|false
	{
		try {
			$info = $entity->getInfo();
		} catch (FsException) {
			return false;
		}
		if (!$info->exists()) {
			return false;
		}
		$size = $info->getSize();

		return $size === null ? false : $size;
	}

	private static function dispatchesWithoutExistingInfo(string $funcName, array $args): bool
	{
		return match ($funcName) {
			'file_put_contents', 'mkdir', 'symlink', 'touch', 'link' => true,
			'fopen' => self::fopenModeCreates((string) ($args[1] ?? 'r')),
			default => false,
		};
	}

	private static function fopenModeCreates(string $mode): bool
	{
		$mode = \str_replace(['b', 't'], '', $mode);

		return $mode !== '' && \str_contains('waxc', $mode[0]);
	}

	/** @param list<mixed> $args */
	private static function dispatchStartCreate(
		EntityInterface $entity,
		PathInterface $path,
		PathInterface $entityPath,
		string $funcName,
		array $args,
	): mixed {
		$result = match ($funcName) {
			'file_put_contents' => self::dispatchFilePutContents($entity, $args),
			'mkdir' => self::phpBool($entity->mkdir(new DirOption(
				permissions: (int) ($args[1] ?? 0777),
				recursive: (bool) ($args[2] ?? false),
				context: $args[3] ?? null,
			))),
			'symlink' => self::phpBool($entity->symlinkTo((string) ($args[0] ?? ''))),
			'touch' => self::phpBool(self::dispatchTouch($entity, $entityPath, $args)),
			'link' => self::phpBool(
				($target = self::resolveEntityAt('link', $args, 0)) !== null
					? $target->linkTo($entity, $args[2] ?? null)
					: null,
			),
			'fopen' => self::dispatchFopen($entity, $args),
			default => throw new RuntimeException(\sprintf('Unsupported create fs function: %s()', $funcName)),
		};
		if (\in_array($funcName, ['mkdir', 'symlink', 'link'], true) && $result === true) {
			self::invalidateStatCache($entityPath->getPath());
		}

		return $result;
	}

	/** @param list<mixed> $args */
	private static function dispatchTouch(EntityInterface $entity, PathInterface $entityPath, array $args): ?bool
	{
		$ok = $entity->touch(
			isset($args[1]) ? (int) $args[1] : null,
			isset($args[2]) ? (int) $args[2] : null,
		);
		if ($ok === true) {
			self::invalidateStatCache($entityPath->getPath());
		}

		return $ok;
	}

	/** @param list<mixed> $args */
	private static function dispatchStartExisting(
		EntityInterface $entity,
		PathInterface $path,
		\raidkon\unified\fs\interfaces\EntityInfoInterface $info,
		PathInterface $entityPath,
		string $funcName,
		array $args,
	): mixed {
		$result = match ($funcName) {
			'is_writable' => $entity->isWritable(),
			'is_readable' => $entity->isReadable(),
			'is_executable' => $info->isExecutable(),
			'file_exists' => $entity->exists(),
			'is_dir' => $entity->isDir(),
			'is_file' => $entity->isFile(),
			'is_link' => $entity->isLink(),
			'readlink' => self::phpOrFalse($info->getLinkTarget()),
			'lstat' => self::statToPhp($info->getLstat()),
			'stat' => self::statToPhp($info->getStat()),
			'file_get_contents' => self::dispatchFileGetContents($entity, $args),
			'readfile' => self::dispatchReadfile($entity, $args),
			'file' => self::fileFromEntity($entity, $args),
			'fopen' => self::dispatchFopen($entity, $args),
			'filesize' => self::dispatchFilesize($entity),
			'filetype' => self::pathTypeToPhp($info->getType()),
			'filemtime' => self::phpOrFalse($info->getModificationTime()),
			'fileatime' => self::phpOrFalse($info->getAccessTime()),
			'filectime' => self::phpOrFalse($info->getMetadataChangeTime()),
			'fileperms' => self::phpOrFalse($info->getPerms()),
			'fileowner' => self::phpOrFalse($info->getOwner()),
			'filegroup' => self::phpOrFalse($info->getGroup()),
			'fileinode' => self::phpOrFalse($info->getInode()),
			'linkinfo' => self::phpOrFalse($info->getLinkInfo()),
			'mime_content_type' => self::phpOrFalse($info->getMimeContentType()),
			'md5_file' => self::phpOrFalse($entity->hash(
				'md5',
				new HashOption(binary: (bool) ($args[1] ?? false)),
			)),
			'unlink' => self::phpBool(self::dispatchUnlink($entity, $entityPath, $args)),
			'rmdir' => self::phpBool($entity->rmdir($args[1] ?? null)),
			'chmod' => self::phpBool($entity->setChmod((int) ($args[1] ?? 0))),
			'chown' => self::phpBool($entity->setChown($args[1] ?? 0)),
			'chgrp' => self::phpBool($entity->setChgrp($args[1] ?? 0)),
			'scandir' => self::scandirFromPath($path, $args),
			'opendir' => self::dispatchOpendir($entity, $entityPath),
			'realpath' => self::phpOrFalse($entity->realpath()),
			'rename' => self::phpBool(
				($destination = self::resolveEntityAt('rename', $args, 1)) !== null
					? $entity->renameTo($destination, $args[2] ?? null)
					: null,
			),
			'highlight_file', 'show_source' => self::dispatchHighlightFile($entity, $args),
			'disk_free_space', 'diskfreespace' => self::phpOrFalse(
				FsRegistry::resolve($entityPath)->diskFreeSpace($entityPath),
			),
			'disk_total_space' => self::phpOrFalse(
				FsRegistry::resolve($entityPath)->diskTotalSpace($entityPath),
			),
			'dir' => self::dispatchDir($entity, $entityPath),
			'chroot' => FsRegistry::resolve($entityPath)->setChmod($entityPath, $args[1]),
			'tempnam' => self::dispatchTempnam($entity, $entityPath, $args),
			default => throw new RuntimeException(\sprintf('Unsupported fs function: %s()', $funcName)),
		};
		if (\in_array($funcName, ['unlink', 'rmdir', 'chmod', 'chown', 'chgrp', 'rename'], true) && $result === true) {
			self::invalidateStatCache($entityPath->getPath());
		}

		return $result;
	}

	/** @param list<mixed> $args */
	private static function dispatchUnlink(EntityInterface $entity, PathInterface $entityPath, array $args): ?bool
	{
		$ok = $entity->unlink($args[1] ?? null);
		if ($ok === true) {
			self::invalidateStatCache($entityPath->getPath());
		}

		return $ok;
	}

	private static function invalidateStatCache(string $path): void
	{
		if ($path !== '') {
			\clearstatcache(true, $path);
			$parent = \dirname($path);
			if ($parent !== '' && $parent !== '.' && $parent !== $path) {
				\clearstatcache(true, $parent);
			}
		} else {
			\clearstatcache();
		}
		EntityDirectoryStream::invalidateForPathChange($path);
	}

	private static function dispatchStart(PathInterface $path, string $funcName, array $args): mixed
	{
		if ($funcName === 'pathinfo') {
			return self::dispatchPathinfo($path, $args);
		}

		$entity = $path->entity();
		$entityPath = $entity->getPath();

		if (self::dispatchesWithoutExistingInfo($funcName, $args)) {
			return self::dispatchStartCreate($entity, $path, $entityPath, $funcName, $args);
		}

		$info = $entity->getInfo();

		return self::dispatchStartExisting($entity, $path, $info, $entityPath, $funcName, $args);
	}

	/** @param list<mixed> $args */
	private static function dispatch(string $funcName, array $args): mixed
	{
		$funcName = \strtolower(\ltrim($funcName, '\\'));

		if ($funcName === 'dirname' || $funcName === 'basename') {
			return self::invokePhpInternal($funcName, $args);
		}

		try {
			switch ($funcName) {
				case 'copy':
					return self::handlerCopy($args);
				case 'glob':
					return self::handlerGlob($args);
			}

			$meta = self::get($funcName);
			if ($meta === null) {
				throw new RuntimeException('Function "' . $funcName . '" is not available');
			}

			if (self::isNativeCwd($funcName)) {
				$cwd = \getcwd();
				$normalized = self::normalizeArgs($args, $cwd, $meta['path_slots'], $meta['kinds']);

				return self::nativeCwd($funcName, $args, $normalized);
			}

			if (!$sourcePath = self::getSourcePath($funcName, $args)) {
				if ($funcName === 'fopen') {
					return self::invokePhpInternal($funcName, $args);
				}

				return self::getFallbackResult($funcName);
			}

			if (self::argsUseStreamWrapper($funcName, $args)) {
				return self::invokePhpInternal($funcName, $args);
			}

			$cwd = \getcwd();
			$normalized = self::normalizeArgs($args, $cwd, $meta['path_slots'], $meta['kinds']);
			$pathSlot = ($funcName === 'symlink' || $funcName === 'link') ? 1 : 0;
			$resolved = $normalized[$pathSlot] ?? $sourcePath;

			if (!\is_string($resolved) || $resolved === '') {
				return self::getFallbackResult($funcName);
			}

			$path = Path::absolute($resolved);
			$pathObj = Path::of($path);

			try {
				return self::dispatchStart($pathObj, $funcName, $args);
			} catch (FsException $e) {
				if (!Rule::isMuted(Rule::FS)) {
					throw $e;
				}
			}

            throw new RuntimeException('Function "' . $funcName . '" is not available');
		} catch (FsException $e) {
			return self::getFallbackResult($funcName);
		}
	}

	private static function normalizeRelativePath(string $path, string|false $cwd): string
	{
		if ($path === '' || \preg_match('#^[a-zA-Z][a-zA-Z0-9+.-]*://#', $path) === 1) {
			return Path::normalize($path);
		}
		if (!\str_starts_with($path, '/')) {
			$base = \is_string($cwd) && $cwd !== '' ? \rtrim($cwd, '/') : '';
			$path = ($base !== '' ? $base : '') . '/' . \ltrim($path, '/');
		}

		return Path::normalize($path);
	}

	/**
	 * @param list<mixed> $args
	 * @param list<int> $pathSlots
	 * @param array<int, string> $kinds
	 * @return list<mixed>
	 */
	private static function normalizeArgs(array $args, string|false $cwd, array $pathSlots, array $kinds): array
	{
		$normalized = $args;
		foreach ($pathSlots as $slot) {
			if (!\array_key_exists($slot, $args)) {
				continue;
			}
			$value = $args[$slot];
			if (!\is_string($value) || $value === '') {
				continue;
			}
			$kind = $kinds[$slot] ?? self::KIND_PATH;
			if ($kind === self::KIND_PATTERN && !\str_contains($value, '/')) {
				$normalized[$slot] = $value;
				continue;
			}
			$norm = self::normalizeRelativePath($value, $cwd);
			if ($kind === self::KIND_PATH) {
				$norm = Path::normalize($norm);
			}
			$normalized[$slot] = $norm;
		}

		return $normalized;
	}

	/**
	 * @param list<mixed> $args
	 * @param array<int, mixed> $normalized
	 */
	private static function nativeCwd(string $funcName, array $args, array $normalized): mixed
	{
		if ($funcName === 'getcwd') {
			$cwd = \getcwd();
			if (!\is_string($cwd)) {
				return false;
			}

			return AliasRegistry::resolve($cwd);
		}

		$callArgs = $args;
		if (isset($normalized[0]) && \is_string($normalized[0])) {
			$callArgs[0] = AliasRegistry::resolve($normalized[0]);
		}

		return self::invokePhpInternal('chdir', $callArgs);
	}

    /** @param list<mixed> $args */
    private static function handlerCopy(array $args): bool
    {
        $from = $args[0] ?? null;
        $to = $args[1] ?? null;
        if (!\is_string($from) || !\is_string($to) || $from === '' || $to === '') {
            return false;
        }

        $readArgs = [$from];
        if (\array_key_exists(2, $args) && $args[2] !== null) {
            $readArgs[] = false;
            $readArgs[] = $args[2];
        }

        $fromEntity = self::resolveEntityAt('file_get_contents', $readArgs, 0);
        if ($fromEntity === null) {
            return self::invokePhpInternal('copy', $args);
        }

        $writeArgs = [$to, ''];
        if (\array_key_exists(2, $args) && $args[2] !== null) {
            $writeArgs[] = 0;
            $writeArgs[] = $args[2];
        }

        $toEntity = self::resolveEntityAt('file_put_contents', $writeArgs, 0);
        $toAbs = Path::normalize(\raidkon\unified\fs\handler\path\absolute($to));
        if ($toEntity === null || !self::pathUnderRegisteredMount($toAbs)) {
            return self::copyEntityToNativePath($fromEntity, $to);
        }

        $contents = self::dispatchFileGetContents($fromEntity, $readArgs);
        if ($contents === false) {
            return false;
        }

        $writeArgs[1] = $contents;
        $written = self::dispatchFilePutContents($toEntity, $writeArgs);

        return self::phpOrFalse($written) !== false;
    }

    private static function copyEntityToNativePath(EntityInterface $fromEntity, string $to): bool
    {
        $contents = $fromEntity->getContent();
        if ($contents === null) {
            return false;
        }

        $parent = \dirname($to);
        if ($parent !== '' && $parent !== '.' && !\is_dir($parent) && !\mkdir($parent, 0777, true) && !\is_dir($parent)) {
            return false;
        }

        return self::invokePhpInternal('file_put_contents', [$to, $contents]) !== false;
    }

    /** @param list<mixed> $args @return list<string>|false */
    private static function handlerGlob(array $args): array|false
    {
        $pattern = $args[0] ?? null;
        if (!\is_string($pattern) || $pattern === '') {
            return false;
        }

        $flags = (int) ($args[1] ?? 0);
        if (self::globPatternUsesNativePhp($pattern, $flags)) {
            return self::invokePhpInternal('glob', $args);
        }

        if (\str_contains($pattern, '[') && \str_contains($pattern, '/')) {
            $paths = self::globBracketWalk($pattern, $flags);
        } else {
            $finder = self::configureFinderForGlob($pattern, $flags);
            $markDirs = \defined('GLOB_MARK') && ($flags & \GLOB_MARK) !== 0;
            $paths = [];
            foreach ($finder->entities() as $entity) {
                $path = $entity->getPath()->getPath();
                if ($markDirs && $entity->isDir()) {
                    $path = \rtrim($path, '/') . '/';
                }
                $paths[] = $path;
            }
        }

        $markDirs = \defined('GLOB_MARK') && ($flags & \GLOB_MARK) !== 0;
        if ($markDirs) {
            foreach ($paths as $i => $path) {
                if (\is_dir($path)) {
                    $paths[$i] = \rtrim($path, '/') . '/';
                }
            }
        }

        if (\defined('GLOB_NOSORT') && ($flags & \GLOB_NOSORT) === 0) {
            \sort($paths, \SORT_STRING);
        }

        return \array_values(\array_unique($paths));
    }

    /** Bracket patterns with path separators — explicit tree walk + fnmatch. */
    private static function globBracketWalk(string $pattern, int $flags): array
    {
        $dir = self::globPatternDirPart($pattern, $flags);
        if ($dir === '') {
            return [];
        }
        $root = Path::normalize(\raidkon\unified\fs\handler\path\absolute($dir));
        if (!self::pathUnderRegisteredMount($root)) {
            return [];
        }

        $fnmFlags = \defined('FNM_PATHNAME') ? \FNM_PATHNAME : 0;
        if (\defined('GLOB_NOESCAPE') && ($flags & \GLOB_NOESCAPE) !== 0 && \defined('FNM_NOESCAPE')) {
            $fnmFlags |= \FNM_NOESCAPE;
        }
        $onlyDir = \defined('GLOB_ONLYDIR') && ($flags & \GLOB_ONLYDIR) !== 0;
        $markDirs = \defined('GLOB_MARK') && ($flags & \GLOB_MARK) !== 0;

        $paths = [];
        $iterator = new EntitiesIterator(
            Path::of($root),
            new IteratorOption(skipDotDirs: true, recursive: true),
        );
        foreach ($iterator as $entity) {
            $path = Path::normalize($entity->getPath()->getNormalize(true));
            if ($onlyDir && !$entity->isDir()) {
                continue;
            }
            if (!\fnmatch($pattern, $path, $fnmFlags)) {
                continue;
            }
            if ($markDirs && $entity->isDir()) {
                $paths[] = \rtrim($path, '/') . '/';
            } else {
                $paths[] = $path;
            }
        }

        return $paths;
    }

    /** Absolute patterns outside FsRegistry mounts → native glob (/tmp/* under P10 cwd). */
    private static function globPatternUsesNativePhp(string $pattern, int $flags = 0): bool
    {
        $dir = self::globPatternDirPart($pattern, $flags);
        if ($dir === '' || $dir[0] !== '/') {
            return false;
        }
        $abs = Path::normalize(\raidkon\unified\fs\handler\path\absolute($dir));

        return !self::pathUnderRegisteredMount($abs);
    }

    private static function pathUnderRegisteredMount(string $absolutePath): bool
    {
        $path = \rtrim($absolutePath, '/');
        foreach (FsRegistry::list() as $mount) {
            $prefix = \rtrim($mount, '/');
            if ($prefix === '') {
                continue;
            }
            if ($path === $prefix || \str_starts_with($path, $prefix . '/')) {
                return true;
            }
        }

        return false;
    }

    private static function globPatternDirPart(string $pattern, int $flags = 0): string
    {
        $metaRegex = (\defined('GLOB_BRACE') && ($flags & \GLOB_BRACE) !== 0)
            ? '#[*?[{]#'
            : '#[*?\[]#';
        if (\preg_match($metaRegex, $pattern, $match, PREG_OFFSET_CAPTURE)) {
            $prefix = \substr($pattern, 0, (int) $match[0][1]);
            $slash = \strrpos($prefix, '/');
            if ($slash === false) {
                return '';
            }

            return \rtrim(\substr($prefix, 0, $slash), '/');
        }
        if (\str_ends_with($pattern, '/')) {
            return \rtrim($pattern, '/');
        }
        $dir = \dirname($pattern);

        return ($dir === '.' || $dir === '\\') ? '' : $dir;
    }


    private static function configureFinderForGlob(string $pattern, int $flags): Finder
    {
        $finder = Finder::create();
        $finder->setPattern($pattern);
        $finder->setOptions(new FinderOption(
            markDirectories: \defined('GLOB_MARK') && ($flags & \GLOB_MARK) !== 0,
            sortResults: !\defined('GLOB_NOSORT') || ($flags & \GLOB_NOSORT) === 0,
            matchLiteralWhenNoWildcards: !\defined('GLOB_NOCHECK') || ($flags & \GLOB_NOCHECK) === 0,
            noBackslashEscape: \defined('GLOB_NOESCAPE') && ($flags & \GLOB_NOESCAPE) !== 0,
            onlyDirectories: \defined('GLOB_ONLYDIR') && ($flags & \GLOB_ONLYDIR) !== 0,
            stopOnReadError: \defined('GLOB_ERR') && ($flags & \GLOB_ERR) !== 0,
            expandBraces: \defined('GLOB_BRACE') && ($flags & \GLOB_BRACE) !== 0,
        ));

        return $finder;
    }
}
