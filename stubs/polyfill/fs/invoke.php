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
     {}

	/**
	 * Копия invoke-args: отдельный массив + отвязка строк ext (XMLWriter::outputMemory и т.п.).
	 * Literal call-site `[$path, $writer->outputMemory()]` нельзя прокидывать в dispatch как есть.
	 *
	 * @param array<int|string, mixed> $args
	 * @return array<int|string, mixed>
	 */
	private static function materializeArgs(array $args): array
	 {}

	/** @return array{dispatch: string, path_slots: list<int>, kinds: array<int, string>}|null */
	private static function get(string $func): ?array
	 {}

	/** @param list<mixed> $args */
	private static function invokePhpInternal(string $funcName, array $args): mixed
	 {}

	private static function isNativeCwd(string $func): bool
	 {}

	private static function isStreamWrapperPath(string $path): bool
	 {}

	/** @param list<mixed> $args */
	private static function argsUseStreamWrapper(string $funcName, array $args): bool
	 {}

	/** @return array{dispatch: string, path_slots: list<int>, kinds: array<int, string>}|null */
	private static function defaultPrimaryMeta(string $func): ?array
	 {}

	/**
	 * Первый path-аргумент вызова (для resolve handler / dispatch).
	 *
	 * @param list<mixed> $args
	 */
	private static function getSourcePath(string $funcName, array $args): string|false
	 {}

	/**
	 * Нет валидного source path — результат как у нативного PHP при ошибке (без throw).
	 *
	 * @see https://www.php.net/manual/en/ref.fileinfo.php и смежные разделы
	 */
	private static function getFallbackResult(string $funcName): mixed
	 {}

	private static function phpBool(?bool $value): bool
	 {}

	private static function phpOrFalse(mixed $value): mixed
	 {}

	private static function pathTypeToPhp(?PathType $type): string|false
	 {}

	/** @param list<mixed> $args */
	private static function pathArg(array $args, string $path, int $slot = 0): array
	 {}

	/** @param list<mixed> $args */
	private static function readOptionFromArgs(array $args): ReadOption
	 {}

	/** @param list<mixed> $args */
	private static function writeOptionFromArgs(array $args): WriteOption
	 {}

	private static function dispatchFileGetContents(EntityInterface $entity, array $args): string|false
	 {}

	/** ISSUE-013: stream resource must be read, not cast to "Resource id #N". */
	private static function filePutContentsPayload(mixed $data): string
	 {}

	/** @param list<mixed> $args */
	private static function dispatchFilePutContents(EntityInterface $entity, array $args): int|false
	 {}

	/** @param list<mixed> $args */
	private static function dispatchReadfile(EntityInterface $entity, array $args): int|false
	 {}

	/** @param list<mixed> $args */
	private static function dispatchHighlightFile(EntityInterface $entity, array $args): string|bool
	 {}

	/** @param list<mixed> $args */
	private static function dispatchTempnam(EntityInterface $entity, PathInterface $entityPath, array $args): string|false
	 {}

	/** @param list<mixed> $args */
	private static function dispatchFopen(EntityInterface $entity, array $args): mixed
	 {}

	/** @param list<mixed> $args */
	private static function resolvePathArg(string $funcName, array $args, int $slot): string|false
	 {}

	/** @param list<mixed> $args */
	private static function resolveEntityAt(string $funcName, array $args, int $slot): ?EntityInterface
	 {}

	/** @return array<string, int>|false */
	private static function statToPhp(?StatInfoInterface $stat): array|false
	 {}

	/** @param list<mixed> $args */
	private static function fileFromEntity(EntityInterface $entity, array $args): array|false
	 {}

	/** @param list<mixed> $args @return list<string>|false */
	private static function scandirFromPath(PathInterface $path, array $args): array|false
	 {}

	/** @param list<mixed> $args */
	private static function dispatchPathinfo(PathInterface $path, array $args): array|string
	 {}

	/** @return \resource|false */
	private static function dispatchOpendir(EntityInterface $entity, PathInterface $entityPath): mixed
	 {}

	private static function dispatchDir(EntityInterface $entity, PathInterface $entityPath): Directory|false
	 {}

	private static function dispatchFilesize(EntityInterface $entity): int|false
	 {}

	private static function dispatchesWithoutExistingInfo(string $funcName, array $args): bool
	 {}

	private static function fopenModeCreates(string $mode): bool
	 {}

	/** @param list<mixed> $args */
	private static function dispatchStartCreate(
		EntityInterface $entity,
		PathInterface $path,
		PathInterface $entityPath,
		string $funcName,
		array $args,
	): mixed  {}

	/** @param list<mixed> $args */
	private static function dispatchTouch(EntityInterface $entity, PathInterface $entityPath, array $args): ?bool
	 {}

	/** @param list<mixed> $args */
	private static function dispatchStartExisting(
		EntityInterface $entity,
		PathInterface $path,
		\raidkon\unified\fs\interfaces\EntityInfoInterface $info,
		PathInterface $entityPath,
		string $funcName,
		array $args,
	): mixed  {}

	/** @param list<mixed> $args */
	private static function dispatchUnlink(EntityInterface $entity, PathInterface $entityPath, array $args): ?bool
	 {}

	private static function invalidateStatCache(string $path): void
	 {}

	private static function dispatchStart(PathInterface $path, string $funcName, array $args): mixed
	 {}

	/** @param list<mixed> $args */
	private static function dispatch(string $funcName, array $args): mixed
	 {}

	private static function normalizeRelativePath(string $path, string|false $cwd): string
	 {}

	/**
	 * @param list<mixed> $args
	 * @param list<int> $pathSlots
	 * @param array<int, string> $kinds
	 * @return list<mixed>
	 */
	private static function normalizeArgs(array $args, string|false $cwd, array $pathSlots, array $kinds): array
	 {}

	/**
	 * @param list<mixed> $args
	 * @param array<int, mixed> $normalized
	 */
	private static function nativeCwd(string $funcName, array $args, array $normalized): mixed
	 {}

    /** @param list<mixed> $args */
    private static function handlerCopy(array $args): bool
     {}

    private static function copyEntityToNativePath(EntityInterface $fromEntity, string $to): bool
     {}

    /** @param list<mixed> $args @return list<string>|false */
    private static function handlerGlob(array $args): array|false
     {}

    /** Bracket patterns with path separators — explicit tree walk + fnmatch. */
    private static function globBracketWalk(string $pattern, int $flags): array
     {}

    /** Absolute patterns outside FsRegistry mounts → native glob (/tmp/* under P10 cwd). */
    private static function globPatternUsesNativePhp(string $pattern, int $flags = 0): bool
     {}

    private static function pathUnderRegisteredMount(string $absolutePath): bool
     {}

    private static function globPatternDirPart(string $pattern, int $flags = 0): string
     {}

    private static function configureFinderForGlob(string $pattern, int $flags): Finder
     {}
}
