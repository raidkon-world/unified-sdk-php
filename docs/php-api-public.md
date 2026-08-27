# Unified PHP API — публичный справочник

Публичный PHP API расширения **raidkon-unified** (`reference/php-inc/` — эталон; runtime — C `.so`). Сигнатуры без тел реализации.

**Эталон:** `ext/raidkon-unified/sdk/php/reference/php-inc/`

**Связанные документы:** [README.md](README.md) · [polyfill.md](polyfill.md) · [php-api-inner.md](php-api-inner.md) · [architecture.md](../../../docs/fs/architecture.md) · [c-api.md](c-api.md)

*Версия: raidkon-unified only.*

---

## Обзор namespace

| Namespace | Назначение | Эталон в `reference/php-inc/` |
|-----------|------------|-------------------|
| `raidkon\unified\fs` | OOP FS API и реестры (`Path`, `Finder`, `AliasRegistry`, `FsRegistry`) | `fs/*.inc`, `fs/interface/*.php` |
| `raidkon\unified\exec` | Перехват exec/proc_* для packed-скриптов | `exec/command.inc` (+ `exec/exec.inc` из `extension_dir`) |
| `raidkon\unified\exceptions` | Базовые исключения и `Rule` | `exceptions/exceptions.inc`, bootstrap `Rule.php` |
| `raidkon\unified\exceptions\fs` | Исключения файловых операций | `exceptions/fs/*.php` |

**Загружается из `extension_dir` при RINIT-bootstrap** (файлы отсутствуют в репозитории unified, но обязательны для полного API):

| Артефакт | Символы |
|----------|---------|
| `fs/interface/*.php` | enums, value objects, интерфейсы `raidkon\unified\fs` |
| `fs/registry.inc` | `FsRegistry` |
| `exceptions/Rule.php` | `raidkon\unified\exceptions\Rule` |
| `exec/exec.inc` | polyfill-функции `raidkon\unified\exec\*` |

В репозитории unified: `AliasRegistry` (`fs/alias.inc`), `Path`/`Finder`/readers (`fs/path.inc`, `fs/finder.inc`), `Execute`/`ExecuteRegistry` (`exec/Execute*.inc`), базовые исключения (`exceptions/exceptions.inc`), полный набор FS-исключений (`exceptions/fs/*.php`). Builtin-polyfill и SPL — см. [polyfill.md](polyfill.md).

---

## Политика ошибок

| Ситуация | Нативный PHP | Unified FS (`PathEntity`, `PathInfo` getters) |
|----------|--------------|-----------------------------------------------|
| Ошибка FS-op | `false` | **throw** (`raidkon\unified\exceptions\fs\*`) |
| + `Rule::mute(Rule::FS)` | `false` | **`null`** (не `false`) |
| Проверки (`exists`, `isFile`, …) | `false` | `false` |
| Нет метаданных | — | `null` в getters |

Builtin-polyfill `raidkon\unified\polyfill\fs\*` — см. [polyfill.md](polyfill.md) § `polyfill\fs`.

---

## 1. `raidkon\unified\fs`

### 1.1. Enums

*Загружаются из `{extension_dir}/fs/interface/`.*

```php
namespace raidkon\unified\fs;

enum PathMode
{
    case Lazy;
    case LoadFirstCall;
    case LoadNow;
}

enum PathType: string
{
    case File = 'file';
    case Dir = 'dir';
    case Link = 'link';
    case Fifo = 'fifo';
    case Char = 'char';
    case Block = 'block';
    case Socket = 'socket';
    case Unknown = 'unknown';
}

enum WriteMode
{
    case Replace;
    case Append;
}

enum WriteConflictPolicy
{
    case Overwrite;
    case FailIfExists;
}

enum CreateParentsPolicy
{
    case Skip;
    case Create;
}

enum AtomicWriteStrategy
{
    case None;
    case TempAndRename;
}
```

### 1.2. Value objects

*Загружаются из `{extension_dir}/fs/interface/`.*

```php
namespace raidkon\unified\fs;

final readonly class StatInfo
{
    public function __construct(
        public int $dev,
        public int $ino,
        public int $mode,
        public int $nlink,
        public int $uid,
        public int $gid,
        public int $rdev,
        public int $size,
        public int $atime,
        public int $mtime,
        public int $ctime,
        public int $blksize,
        public int $blocks,
    );

    public function perms(): int;
    public function pathType(): PathType;
    public static function fromArray(array $stat): self;
}

final readonly class ReadOption
{
    public function __construct(
        public bool $useIncludePath = false,
        public mixed $context = null,
        public int $offset = 0,
        public ?int $length = null,
    );
}

final readonly class WriteOption
{
    public function __construct(
        public WriteMode $mode = WriteMode::Replace,
        public WriteConflictPolicy $conflict = WriteConflictPolicy::Overwrite,
        public CreateParentsPolicy $createParents = CreateParentsPolicy::Skip,
        public AtomicWriteStrategy $atomic = AtomicWriteStrategy::None,
        public bool $lock = false,
        public mixed $context = null,
    );
}

final readonly class OpenOption
{
    public function __construct(
        public bool $useIncludePath = false,
        public mixed $context = null,
    );
}

final readonly class HashOption
{
    public function __construct(
        public bool $binary = false,
    );
}

final readonly class FinderOption
{
    public function __construct(
        public bool $markDirectories = false,
        public bool $sortResults = true,
        public bool $matchLiteralWhenNoWildcards = true,
        public bool $noBackslashEscape = false,
        public bool $onlyDirectories = false,
        public bool $stopOnReadError = false,
        public bool $expandBraces = false,
    );
}
```

### 1.3. Interfaces

*Загружаются из `{extension_dir}/fs/interface/`.*

```php
namespace raidkon\unified\fs;

interface TreeQueryInterface
{
    public function getReadMode(): PathMode;
    public function setReadMode(PathMode $mode): static;
    public function isRecursive(): bool;
    public function setRecursive(bool $enable = true): static;
    public function isSkipDotDirs(): bool;
    public function setSkipDotDirs(bool $skip = true): static;
    public function setFilterCallback(\Closure $callback): static;
    public function hasFilterCallback(): bool;
    public function clearFilterCallback(): static;
}

interface PathAccessInterface
{
    public function getReader(): PathReaderInterface;
    public function entity(): PathEntityInterface;
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
    public function getContent(?ReadOption $option = null): ?string;
    public function putContent(string $data, ?WriteOption $option = null): ?int;
}

interface FinderAccessInterface
{
    public function getReader(): FinderReaderInterface;
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
}

interface CollectionReaderInterface
{
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
}

interface PathReaderInterface extends CollectionReaderInterface
{
    public function entity(): PathEntityInterface;
}

interface FinderReaderInterface extends CollectionReaderInterface
{
}

interface PathIteratorInterface extends \Iterator
{
    public function current(): PathEntityInterface;
    public function key(): int;
}

interface PathInterface extends TreeQueryInterface, PathAccessInterface
{
    public function __toString(): string;
    public function getPath(): string;
    public function setPath(string $path): static;
    public function normalize(): static;
    public function toStream(): string;
    public function toCanonical(): string;
    public function getAbsolutePath(): string;
    public function getInfo(): PathInfoInterface;
    public function dirname(int $levels = 1): string;
    public function basename(string $suffix = ''): string;
}

interface FinderInterface extends TreeQueryInterface, FinderAccessInterface
{
    public function getPattern(): string;
    public function setPattern(string $pattern): static;
    public function getOptions(): FinderOption;
    public function setOptions(FinderOption $options): static;
    public function getRoot(): ?PathInterface;
    public function setRoot(?PathInterface $path): static;
    public function getBase(): ?PathInterface;
    public function setBase(?PathInterface $path): static;
}

interface PathInfoInterface
{
    public function getPath(): PathInterface;
    public function exists(): bool;
    public function isFile(): bool;
    public function isDir(): bool;
    public function isLink(): bool;
    public function isReadable(): bool;
    public function isWritable(): bool;
    public function isExecutable(): bool;
    public function getSize(): ?int;
    public function getType(): ?PathType;
    public function getMimeContentType(): ?string;
    public function getModificationTime(): ?int;
    public function getAccessTime(): ?int;
    public function getMetadataChangeTime(): ?int;
    public function getPerms(): ?int;
    public function getOwner(): ?int;
    public function getGroup(): ?int;
    public function getInode(): ?int;
    public function getStat(): ?StatInfo;
    public function getLstat(): ?StatInfo;
    public function getLinkTarget(): ?string;
    public function getLinkInfo(): ?int;
}

interface PathEntityInterface
{
    public function __toString(): string;
    public function getPath(): PathInterface;
    public function getInfo(): PathInfoInterface;
    public function getContent(?ReadOption $option = null): ?string;
    public function putContent(string $data, ?WriteOption $option = null): ?int;
    public function open(string $mode, ?OpenOption $option = null): mixed;
    public function exists(): bool;
    public function isFile(): bool;
    public function isDir(): bool;
    public function isLink(): bool;
    public function isReadable(): bool;
    public function isWritable(): bool;
    public function isExecutable(): bool;
    public function hash(string $algorithm, ?HashOption $option = null): ?string;
    public function setChmod(int $permissions): ?bool;
    public function setChown(int|string $user): ?bool;
    public function setChgrp(int|string $group): ?bool;
    public function touch(?int $mtime = null, ?int $atime = null): ?bool;
    public function unlink(mixed $context = null): ?bool;
    public function mkdir(int $permissions = 0777, bool $recursive = false, mixed $context = null): ?bool;
    public function rmdir(mixed $context = null): ?bool;
    public function renameTo(PathEntityInterface $destination, mixed $context = null): ?bool;
    public function copyTo(PathEntityInterface $destination, mixed $context = null): ?bool;
    public function linkTo(PathEntityInterface $link, mixed $context = null): ?bool;
    public function symlinkTo(string $target): ?bool;
    public function realpath(): ?string;
}

interface FsInterface
{
    public function isOwn(PathInterface $path): bool;
    public function getReaderByPath(PathInterface $path): PathReaderInterface;
    public function getReaderByFinder(FinderInterface $finder): FinderReaderInterface;
}

interface AliasRegistryInterface
{
    public static function register(string $mount, string $dest): void;
    public static function unregister(string $mount): void;
    public static function clear(): void;
    public static function has(string $mount): bool;
    /** @return list<string> */
    public static function list(): array;
    /** @return list<string>|null */
    public static function get(string $mount): ?array;
    public static function resolve(string $present): string;
    public static function unresolve(string $stream): string;
}

interface FsRegistryInterface
{
    public static function register(string $pathPrefix, FsInterface $handler, int $priority = 0): void;
    public static function unregister(FsInterface $handler): void;
    public static function unregisterByPrefix(string $pathPrefix): void;
    public static function clear(): void;
    public static function has(string $pathPrefix): bool;
    /** @return list<string> */
    public static function list(): array;
    public static function get(string $pathPrefix): ?FsInterface;
    public static function resolve(PathInterface $path): ?FsInterface;
}
```

### 1.4. Классы-реализации

```php
namespace raidkon\unified\fs;

final class PathIterator implements PathIteratorInterface
{
    /** @param list<PathEntityInterface> $entities */
    public function __construct(array $entities);
    public function current(): PathEntityInterface;
    public function key(): int;
    public function next(): void;
    public function valid(): bool;
    public function rewind(): void;
}

final class CPathIterator implements PathIteratorInterface
{
    public function __construct(Path $path);
    public function current(): PathEntityInterface;
    public function key(): int;
    public function next(): void;
    public function valid(): bool;
    public function rewind(): void;
}

final class PathInfo implements PathInfoInterface
{
    public function __construct(PathInterface $path);
    public function getPath(): PathInterface;
    public function exists(): bool;
    public function isFile(): bool;
    public function isDir(): bool;
    public function isLink(): bool;
    public function isReadable(): bool;
    public function isWritable(): bool;
    public function isExecutable(): bool;
    public function getSize(): ?int;
    public function getType(): ?PathType;
    public function getMimeContentType(): ?string;
    public function getModificationTime(): ?int;
    public function getAccessTime(): ?int;
    public function getMetadataChangeTime(): ?int;
    public function getPerms(): ?int;
    public function getOwner(): ?int;
    public function getGroup(): ?int;
    public function getInode(): ?int;
    public function getStat(): ?StatInfo;
    public function getLstat(): ?StatInfo;
    public function getLinkTarget(): ?string;
    public function getLinkInfo(): ?int;
}

final class PathEntity implements PathEntityInterface
{
    public function __construct(PathInterface $path);
    public function __toString(): string;
    public function getPath(): PathInterface;
    public function getInfo(): PathInfoInterface;
    public function getContent(?ReadOption $option = null): ?string;
    public function putContent(string $data, ?WriteOption $option = null): ?int;
    public function open(string $mode, ?OpenOption $option = null): mixed;
    public function exists(): bool;
    public function isFile(): bool;
    public function isDir(): bool;
    public function isLink(): bool;
    public function isReadable(): bool;
    public function isWritable(): bool;
    public function isExecutable(): bool;
    public function hash(string $algorithm, ?HashOption $option = null): ?string;
    public function setChmod(int $permissions): ?bool;
    public function setChown(int|string $user): ?bool;
    public function setChgrp(int|string $group): ?bool;
    public function touch(?int $mtime = null, ?int $atime = null): ?bool;
    public function unlink(mixed $context = null): ?bool;
    public function mkdir(int $permissions = 0777, bool $recursive = false, mixed $context = null): ?bool;
    public function rmdir(mixed $context = null): ?bool;
    public function renameTo(PathEntityInterface $destination, mixed $context = null): ?bool;
    public function copyTo(PathEntityInterface $destination, mixed $context = null): ?bool;
    public function linkTo(PathEntityInterface $link, mixed $context = null): ?bool;
    public function symlinkTo(string $target): ?bool;
    public function realpath(): ?string;
}

final class PathReader implements PathReaderInterface
{
    public function __construct(Path $path);
    public function entity(): PathEntityInterface;
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
}

final class Path implements PathInterface
{
    public static function of(string $path): self;
    public function __toString(): string;
    public function getPath(): string;
    public function setPath(string $path): static;
    public function normalize(): static;
    public function toStream(): string;
    public function toCanonical(): string;
    public function getAbsolutePath(): string;
    public function getInfo(): PathInfoInterface;
    /** @return list<PathEntityInterface> */
    public function listChildEntities(): array;
    public function dirname(int $levels = 1): string;
    public function basename(string $suffix = ''): string;
    public function getReadMode(): PathMode;
    public function setReadMode(PathMode $mode): static;
    public function isRecursive(): bool;
    public function setRecursive(bool $enable = true): static;
    public function isSkipDotDirs(): bool;
    public function setSkipDotDirs(bool $skip = true): static;
    public function setFilterCallback(\Closure $callback): static;
    public function hasFilterCallback(): bool;
    public function clearFilterCallback(): static;
    public function getReader(): PathReaderInterface;
    public function entity(): PathEntityInterface;
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
    public function getContent(?ReadOption $option = null): ?string;
    public function putContent(string $data, ?WriteOption $option = null): ?int;
}

final class FinderReader implements FinderReaderInterface
{
    /** @param list<PathEntityInterface> $entities */
    public function __construct(array $entities);
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
}

final class Finder implements FinderInterface
{
    public function __construct();
    public static function create(): self;
    public function getPattern(): string;
    public function setPattern(string $pattern): static;
    public function getOptions(): FinderOption;
    public function setOptions(FinderOption $options): static;
    public function getRoot(): ?PathInterface;
    public function setRoot(?PathInterface $path): static;
    public function getBase(): ?PathInterface;
    public function setBase(?PathInterface $path): static;
    public function getReadMode(): PathMode;
    public function setReadMode(PathMode $mode): static;
    public function isRecursive(): bool;
    public function setRecursive(bool $enable = true): static;
    public function isSkipDotDirs(): bool;
    public function setSkipDotDirs(bool $skip = true): static;
    public function setFilterCallback(\Closure $callback): static;
    public function hasFilterCallback(): bool;
    public function clearFilterCallback(): static;
    public function getReader(): FinderReaderInterface;
    /** @return list<PathEntityInterface> */
    public function entities(): array;
    public function iterator(): PathIteratorInterface;
}

final class AliasRegistry implements AliasRegistryInterface
{
    public static function register(string $mount, string $dest): void;
    public static function unregister(string $mount): void;
    public static function clear(): void;
    public static function has(string $mount): bool;
    /** @return list<string> */
    public static function list(): array;
    /** @return list<string>|null */
    public static function get(string $mount): ?array;
    public static function resolve(string $present): string;
    public static function unresolve(string $stream): string;
    public static function resolveMountPath(string $path): string;
    public static function normalizeMountPath(string $path): string;
    public static function linkStreamRoot(string $streamRoot): void;
    public static function matchesMountOrStream(string $path): bool;
    public static function primaryMount(): ?string;
    /** @param mixed $value */
    public static function toPresent(mixed $value): mixed;
}

final class FsRegistry implements FsRegistryInterface
{
    public static function register(string $pathPrefix, FsInterface $handler, int $priority = 0): void;
    public static function unregister(FsInterface $handler): void;
    public static function unregisterByPrefix(string $pathPrefix): void;
    public static function clear(): void;
    public static function has(string $pathPrefix): bool;
    /** @return list<string> */
    public static function list(): array;
    public static function get(string $pathPrefix): ?FsInterface;
    public static function resolve(PathInterface $path): ?FsInterface;
}
```

| Метод `AliasRegistry` (вне интерфейса) | Описание |
|----------------------------------------|----------|
| `resolveMountPath` | Разрешить относительный путь относительно unified cwd/mount |
| `normalizeMountPath` | Нормализовать `.` / `..` в mount-пути |
| `linkStreamRoot` | Привязать корень stream wrapper к alias |
| `matchesMountOrStream` | Путь попадает в зону mount или stream |
| `primaryMount` | Первичный present-mount или `null` |
| `toPresent` | Рекурсивно преобразовать stream-пути в present (строки и массивы) |

*`FsRegistry` загружается из `{extension_dir}/fs/registry.inc` при bootstrap.*

---

## 2. `raidkon\unified\exec`

Исходник классов: `inc/exec/command.inc`. Polyfill-функции namespace — bootstrap-артефакт `exec/exec.inc` в `extension_dir`.

```php
namespace raidkon\unified\exec;

final readonly class ParsedCommand
{
    /** @param list<string> $scriptArgs */
    public function __construct(
        public string $phpBinary,
        public string $scriptPath,
        public array $scriptArgs = [],
        public string $form = 'array',
    );
}

final class CommandResolver
{
    /** @param list<mixed> $args */
    public static function dispatch(string $funcName, array $args): mixed;
}
```

Polyfill-функции (делегируют в `CommandResolver::dispatch`; packed-скрипт → `Runner::runExec`, иначе нативный PHP):

```php
function exec(mixed $command, mixed &$output = null, mixed &$result_code = null): mixed;
// Выполнить команду, опционально собрать вывод и код возврата.

function system(mixed $command, mixed &$result_code = null): mixed;
// Выполнить команду с выводом в stdout.

function shell_exec(mixed $command): mixed;
// Выполнить через shell, вернуть stdout целиком.

function passthru(mixed $command, mixed &$result_code = null): mixed;
// Выполнить с прямым выводом в stdout.

function proc_open(
    mixed $command,
    mixed $descriptorSpec,
    mixed &$pipes,
    mixed $cwd = null,
    mixed $env = null,
    mixed $options = null,
): mixed;
// Запустить процесс с дескрипторами.

function popen(mixed $command, mixed $mode): mixed;
// Открыть pipe к процессу.

function proc_close(mixed $process): mixed;
// Закрыть процесс, вернуть код возврата.

function proc_get_status(mixed $process): mixed;
// Статус дочернего процесса.

function proc_terminate(mixed $process, mixed $signal = 15): mixed;
// Завершить процесс сигналом.

function proc_nice(mixed $priority): mixed;
// Изменить приоритет процесса.

function escapeshellarg(mixed $arg): mixed;
// Экранировать аргумент для shell.

function escapeshellcmd(mixed $command): mixed;
// Экранировать команду для shell.
```

---

## 3. `raidkon\unified\exceptions`

### 3.1. Базовые (`exceptions/exceptions.inc`)

```php
namespace raidkon\unified\exceptions;

class Exception extends \Exception
{
}

class RuntimeException extends \RuntimeException
{
}
```

### 3.2. `raidkon\unified\exceptions\fs`

Классы подгружаются при bootstrap из `{extension_dir}/exceptions/fs/*.php` (через `exceptions.inc`). В репозитории unified присутствует только `FileNotFoundException.php`; полный набор типов — артефакт установки:

```php
namespace raidkon\unified\exceptions\fs;

class Exception extends \RuntimeException
{
}

class FileNotFoundException extends Exception
{
}

class NotFoundException extends Exception
{
}

class NotReadableException extends Exception
{
}

class NotWritableException extends Exception
{
}

class ReadException extends Exception
{
}

class WriteException extends Exception
{
}

class OpenException extends Exception
{
}

class OperationException extends Exception
{
}

class PermissionException extends Exception
{
}

class StatException extends Exception
{
}

class TypeException extends Exception
{
}

class HashException extends Exception
{
}

class SymlinkException extends Exception
{
}

class AlreadyExistsException extends Exception
{
}

class HandlerNotFoundException extends Exception
{
}
```

### 3.3. `Rule` (bootstrap `exceptions/Rule.php`)

```php
namespace raidkon\unified\exceptions;

final class Rule
{
    public const FS = 'fs';

    public static function mute(string $rule): void;
    public static function unmute(string $rule): void;
    public static function isMuted(string $rule): bool;

    /** @template T @param \Closure(): T $callback @return T */
    public static function muted(\Closure $callback, string $rule = self::FS): mixed;
}
```

---

## 4. Глобальные функции расширения

```php
namespace raidkon\unified;

function version(): string;
// Версия расширения raidkon-unified.
```

Внутренние C-binding (`raidkon_unified_fs_*`, `raidkon_unified_file_*`) и dispatch plumbing — см. [php-api-inner.md](php-api-inner.md) и [c-api.md](c-api.md).
