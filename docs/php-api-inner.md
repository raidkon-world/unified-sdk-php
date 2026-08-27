# Unified PHP API — внутренний справочник

Внутренний PHP API расширения **raidkon-unified**: dispatch plumbing, C-binding, bootstrap, `@internal` символы.

**Не предназначен для application-кода** — используйте [php-api-public.md](php-api-public.md) и [polyfill.md](polyfill.md).

**Эталон:** `ext/raidkon-unified/sdk/php/reference/php-inc/`

**Связанные документы:**

- [README.md](README.md) — индекс PHP docs
- [polyfill.md](polyfill.md) — polyfill-индекс и справочник FS builtins
- [php-api-public.md](php-api-public.md) — публичный OOP/exec API
- [c-api.md](c-api.md) — C API (`raidkon_fs_*`) и полный список binding-функций
- [c-patches.md](c-patches.md) — что именно патчится в C (overrides, hooks, bootstrap)

---

## Файлы пакета и bootstrap

### RINIT: `src/c/bootstrap.c` → `raidkon_unified_bootstrap_spl_classes()`

Полный порядок слоёв — [polyfill.md](polyfill.md). Ключевые модули fs-bootstrap (`src/c/fs/bootstrap.c`):

| Файл в bootstrap | Namespace / символы | В репозитории `inc/` |
|------------------|---------------------|----------------------|
| `exceptions/exceptions.inc` | `raidkon\unified\exceptions` | да |
| `exceptions/Rule.php` | `raidkon\unified\exceptions\Rule` | да |
| `fs/interfaces.inc` | интерфейсы и enums `raidkon\unified\fs` | да |
| `fs/AliasRegistry.inc` | `AliasRegistry` | да |
| `fs/FsRegistry.inc` | `FsRegistry` | да |
| `fs/Path.inc`, `Entity.inc` | `Path`, `Entity`, … | да |
| `fs/Finder.inc` | `Finder` | да |
| `polyfill/fs/*.inc` | `raidkon\unified\polyfill\fs` (SPL + dispatch) | да |
| `exec/ExecuteRegistry.inc` и стек parser | `raidkon\unified\exec` | да |
| `polyfill/exec/func.inc` | polyfill `raidkon\unified\polyfill\exec\*` | да |

Устаревшие модули (`ns/ns.inc`, `exec/command.inc`, монолит `fs/spl.inc`) сняты — см. [drop.md](drop.md).

### C: `src/c/extension.c` (MINIT / RINIT)

- MINIT: `raidkon_fs_*`, `raidkon_unified_file_register_functions` (`polyfill\fs\*` — [polyfill.md](polyfill.md))
- RINIT: `raidkon_unified_bootstrap_rinit` → SPL bootstrap + INI alias/exec parsers

---

## Dispatch (`raidkon\unified\fs`)

### `fs/dispatch.inc` — не публичный контракт

C hot path: `raidkon_fs_invoke` → `raidkon_unified_fs_invoke_start` / `_invoke_merge` → PHP ниже.

| Символ | Назначение |
|--------|------------|
| `dispatchInternal(string $internal, array $args): mixed` | C callback → FsRegistry → PathEntity |
| `invokeStart`, `invokeMerge`, `invokeContinue` | Нормализация аргументов, merge glob |
| `InvokeMeta` | Метаданные path-slots по builtin-имени |
| `raidkon_unified_fs_dispatch`, `_invoke_start`, `_invoke_merge`, `_invoke_continue` | Глобальные C → PHP callbacks |
| `raidkon_unified_ns_bootstrap_virtual` | RINIT bootstrap для `raidkon\unified\ns\bootstrapFromFsMeta` |

```php
namespace raidkon\unified\fs;

/** @param list<mixed> $args */
function dispatchInternal(string $internal, array $args): mixed;

/** @param list<mixed> $args */
function dispatchScandir(PathInterface $path, string $stream, array $args): mixed;

/** @param list<mixed> $args */
function dispatchOpendir(PathInterface $path, string $stream, array $args): mixed;

/** @param list<mixed> $args */
function invokePhpInternal(string $funcName, array $args): mixed;

function invokeEffectiveCwd(): string|false;
function invokeNormalizeRelativePath(string $path, string|false $cwd): string;

/** @param list<mixed> $args @param list<int> $pathSlots @param array<int, string> $kinds */
function invokeNormalizeArgs(array $args, string|false $cwd, array $pathSlots, array $kinds): array;

/** @param list<mixed> $args */
function invokeStart(string $funcName, array $args, bool $skipDispatch = false): mixed;

/** @param list<mixed> $args */
function invokeMerge(string $funcName, array $args): mixed;

/** @param list<mixed> $results @param list<mixed> $args */
function invokeMergeResults(string $funcName, array $results, array $args): mixed;

/** @param list<mixed> $args */
function invokeFilterArtifacts(string $funcName, mixed $merged, array $args): mixed;

/** @param list<mixed> $args @param array<int, mixed> $normalized */
function invokeNativeCwd(string $funcName, array $args, array $normalized): mixed;

/** @param list<mixed> $args */
function invokeCopyViaContents(array $args): bool;

/** @param list<mixed> $args */
function invokeContinue(string $funcName, array $args): mixed;

final class InvokeMeta { /* DISPATCH_START, DISPATCH_MERGE, get(), isAuxiliary(), isNativeCwd() */ }
```

---

## C-binding на публичных классах

### `Path::getTreeHandle` — не для application-кода

```php
namespace raidkon\unified\fs;

final class Path
{
    public function getTreeHandle(): int;
}
```

| Метод | Возврат | Поведение |
|-------|---------|-----------|
| `getTreeHandle(): int` | `int` | uintptr C handle для `CPathIterator` / `raidkon_unified_fs_tree_iter_*` |

### `CPathIterator` — C-binding

| Деталь | Значение |
|--------|----------|
| `valid()` | `raidkon_unified_fs_tree_iter_valid` |

---

## `raidkon\unified\exec` — внутреннее

```php
namespace raidkon\unified\exec;

final class NativeExec
{
    /** @param list<mixed> $args */
    public static function call(string $func, array $args): mixed;
}
```

Fallback к PHP builtins; вызывается из `CommandResolver`, не для application-кода.

---

## PHP-binding (`raidkon_unified_fs_*`)

Зарегистрированы в C (пакет unified). **Не application-level контракт** — предпочитайте `AliasRegistry`, `FsRegistry`, `Path`.

Полный список C-binding: [c-api.md](c-api.md).

| Группа | Функции |
|--------|---------|
| Core | `raidkon\unified\version(): string` |
| Alias | `raidkon_unified_fs_alias_{register,unregister,clear,has,list,get,resolve,unresolve,link_stream}`, `raidkon_unified_fs_resolve_mount_path`, `raidkon_unified_fs_normalize_mount_path`, `raidkon_unified_fs_matches_mount_or_stream`, `raidkon_unified_fs_primary_mount` |
| Handler | `raidkon_unified_fs_handler_{register,unregister,unregister_by_prefix,clear,has,list,get}` |
| Path/tree | `raidkon_unified_fs_path_{new,release,set_recursive,set_skip_dot_dirs,set_read_mode,list_children}`, `raidkon_unified_fs_tree_iter_{new,release,valid,current,next}` |
| Dispatch | `raidkon_unified_fs_invoke(string $internal, array $args): mixed`, `raidkon_unified_fs_read_file(string $present_path): ?string` |
| Helpers (global) | `raidkon_unified_fs_alias_present(mixed $value): mixed`, `raidkon_unified_fs_alias_resolve(string $path): string`, `raidkon_unified_fs_resolve_mount_path(string $path): string` |

C handlers `zif_raidkon_unified_file_*` регистрируют namespace-функции `raidkon\unified\polyfill\fs\{имя}` (не глобальные overrides). Список — [polyfill.md](polyfill.md) § `polyfill\fs`; детали C — [c-api.md](c-api.md).

---

## INI (`raidkon_unified.*`)

Определены в `c/extension.c`. Используются только самим unified.

| Ключ | Назначение |
|------|------------|
| `alias.name` / `alias.dest` | Mount → stream (`;`-списки) |
| `alias.N.name` / `alias.N.dest` | Доп. alias |
| `chdir` | Present mount после bootstrap |
| `fs_meta` | meta.json для virtual NS |
