# Unified C API — справочник

C API модуля **raidkon-unified** для sibling-расширений и внутреннего dispatch.

**Заголовок:** `ext/raidkon-unified/sdk/php/src/c/fs/api.h`

**Связанные документы:**

- [c-patches.md](c-patches.md) — полный инвентарь C-перехватов, хуков и binding (актуальный код)
- [architecture.md](../../../docs/fs/architecture.md) — целевая архитектура FS
- [README.md](README.md) — индекс PHP docs
- [php-api-public.md](php-api-public.md) — публичный userland API
- [php-api-inner.md](php-api-inner.md) — PHP binding и внутренний dispatch
- [entity.md](../../../docs/fs/entity.md) — эталон семантики FS-ops
- [exceptions.md](../../../docs/fs/exceptions.md) — политика ошибок на PHP-стороне

Userland PHP использует тонкий binding (`raidkon_unified_fs_*`), не прямой вызов `raidkon_fs_*`.

*Версия: stages 1–4. Handler registry хранит PHP-объект (`FsInterface`), не C vtable.*

---

## Обзор слоёв

| Слой | Префикс | Потребитель |
|------|---------|-------------|
| C core | `raidkon_fs_*` | sibling `.so` |
| PHP binding | `raidkon_unified_fs_*` | PHP-реализация (`AliasRegistry`, `Path`, …) |
| PHP builtin overrides | `raidkon_unified_file_*` | Перехват `file_*`, `fopen`, … |
| Extension helpers | `raidkon_unified_*` (прочие) | **внутреннее** — bootstrap, INI |

---

## 1. Lifecycle — внутреннее

Вызывается из `PHP_MINIT` / `PHP_MSHUTDOWN` / `PHP_RSHUTDOWN` расширения. Не стабильный внешний контракт.

```c
void raidkon_fs_alias_minit(void);
void raidkon_fs_alias_mshutdown(void);
void raidkon_fs_alias_rshutdown(void);

void raidkon_fs_registry_minit(void);
void raidkon_fs_registry_mshutdown(void);
void raidkon_fs_registry_rshutdown(void);

void raidkon_fs_binding_register_functions(void);
```

---

## 2. Alias registry (`raidkon_fs_alias_*`)

Mount (present-path) ↔ stream-path. Canonical store в C.

| Символ | Сигнатура | Возврат | Поведение |
|--------|-----------|---------|-----------|
| `raidkon_fs_alias_register` | `(const char *mount, const char *dest)` | `void` | Регистрация mount → stream |
| `raidkon_fs_alias_unregister` | `(const char *mount)` | `void` | Снятие mount |
| `raidkon_fs_alias_clear` | `()` | `void` | Очистка реестра |
| `raidkon_fs_alias_has` | `(const char *mount)` | `bool` | Mount зарегистрирован |
| `raidkon_fs_alias_list` | `()` | `zend_array*` | `list<string>` mounts; `NULL` → пусто |
| `raidkon_fs_alias_get` | `(const char *mount)` | `zend_array*` | `list<string>` streams; `NULL` если mount неизвестен |
| `raidkon_fs_resolve` | `(zend_string *present)` | `zend_string*` | present → stream (longest prefix) |
| `raidkon_fs_unresolve` | `(zend_string *stream)` | `zend_string*` | stream → present |
| `raidkon_fs_resolve_mount_path` | `(zend_string *path)` | `zend_string*` | Относительный path + unified cwd |
| `raidkon_fs_normalize_mount_path` | `(zend_string *path)` | `zend_string*` | Нормализация `.`/`..` |
| `raidkon_fs_matches_mount_or_stream` | `(const char *path, size_t path_len)` | `bool` | Путь в зоне alias/mount |
| `raidkon_fs_primary_mount` | `()` | `const char*` | Первичный mount или `NULL` |
| `raidkon_fs_alias_link_stream_root` | `(const char *stream)` | `void` | Привязка stream root к alias |
| `raidkon_fs_alias_mount_for_bundle_present` | `(zend_string *present)` | `zend_string*` | §9 tree expand для mount present |

---

## 3. Fs handler registry (`raidkon_fs_handler_*`, `raidkon_fs_registry_*`)

Stream prefix → PHP handler (`FsInterface` object в `zval`).

| Символ | Сигнатура | Возврат | Поведение |
|--------|-----------|---------|-----------|
| `raidkon_fs_registry_clear` | `()` | `void` | Очистка |
| `raidkon_fs_handler_register` | `(const char *prefix, zval *handler, int priority)` | `void` | Регистрация handler |
| `raidkon_fs_handler_unregister` | `(zval *handler)` | `void` | По объекту |
| `raidkon_fs_handler_unregister_by_prefix` | `(const char *prefix)` | `void` | По prefix |
| `raidkon_fs_handler_has` | `(const char *prefix)` | `bool` | |
| `raidkon_fs_handler_list` | `()` | `zend_array*` | `list<string>` prefixes |
| `raidkon_fs_handler_get_zval` | `(const char *prefix, zval *out)` | `bool` | Handler по точному prefix |
| `raidkon_fs_handler_resolve_stream` | `(zend_string *stream_path, zval *handler_out)` | `bool` | Longest prefix по stream |
| `raidkon_fs_handler_resolve_present` | `(zend_string *present_path, zval *handler_out)` | `bool` | resolve mount → stream → handler |

---

## 4. Path handles (`raidkon_fs_path_*`)

Opaque handle для composite tree и prefetch.

### 4.1. Типы

```c
typedef enum {
    RAIDKON_FS_MODE_LAZY,              /* 0 */
    RAIDKON_FS_MODE_LOAD_FIRST_CALL,   /* 1 */
    RAIDKON_FS_MODE_LOAD_NOW,          /* 2 */
} raidkon_fs_path_mode_t;

typedef struct _raidkon_fs_path {
    zend_string *canonical;
    raidkon_fs_path_mode_t read_mode;
    bool recursive;
    bool skip_dot_dirs;
    uint32_t refcount;
} raidkon_fs_path_t;
```

### 4.2. Функции

| Символ | Сигнатура | Возврат | Поведение |
|--------|-----------|---------|-----------|
| `raidkon_fs_path_new` | `(zend_string *canonical)` | `raidkon_fs_path_t*` | Новый handle; `NULL` при ошибке |
| `raidkon_fs_path_addref` | `(raidkon_fs_path_t *path)` | `void` | Увеличить refcount |
| `raidkon_fs_path_release` | `(raidkon_fs_path_t *path)` | `void` | Уменьшить refcount; free при 0 |
| `raidkon_fs_path_set_recursive` | `(raidkon_fs_path_t *path, bool enable)` | `void` | Рекурсивный обход |
| `raidkon_fs_path_set_skip_dot_dirs` | `(raidkon_fs_path_t *path, bool skip)` | `void` | Пропуск `.` / `..` |
| `raidkon_fs_path_set_read_mode` | `(raidkon_fs_path_t *path, raidkon_fs_path_mode_t mode)` | `void` | Prefetch mode |
| `raidkon_fs_path_get_canonical` | `(const raidkon_fs_path_t *path)` | `zend_string*` | Canonical present-path |
| `raidkon_fs_path_is_dir` | `(const char *canonical)` | `bool` | Через `raidkon_fs_invoke` |
| `raidkon_fs_path_list_children` | `(raidkon_fs_path_t *path)` | `zend_array*` | `list<string>` canonical children |

---

## 5. Unified tree (`raidkon_fs_tree_*`)

Composite iterator: realfs + mount, canonical paths only.

```c
typedef struct _raidkon_fs_tree_iter raidkon_fs_tree_iter_t;
```

| Символ | Сигнатура | Возврат | Поведение |
|--------|-----------|---------|-----------|
| `raidkon_fs_tree_list_children_canonical` | `(const char *parent_canonical, bool skip_dot_dirs, bool expand_mount)` | `zend_array*` | Прямой listing детей |
| `raidkon_fs_tree_iter_new` | `(raidkon_fs_path_t *path)` | `raidkon_fs_tree_iter_t*` | Новый итератор |
| `raidkon_fs_tree_iter_free` | `(raidkon_fs_tree_iter_t *iter)` | `void` | Освобождение |
| `raidkon_fs_tree_iter_valid` | `(const raidkon_fs_tree_iter_t *iter)` | `bool` | Есть текущий элемент |
| `raidkon_fs_tree_iter_current` | `(const raidkon_fs_tree_iter_t *iter)` | `zend_string*` | Canonical path; `NULL` если invalid |
| `raidkon_fs_tree_iter_next` | `(raidkon_fs_tree_iter_t *iter)` | `void` | Следующий узел |

---

## 6. Invoke и dispatch

| Символ | Сигнатура | Возврат | Поведение |
|--------|-----------|---------|-----------|
| `raidkon_fs_invoke` | `(const char *internal, zval *args, uint32_t num_args, zval *return_value)` | `bool` | `true` — обработано unified; `false` — fallback |
| `raidkon_fs_invoke_present` | `(const char *internal, zend_string *canonical, zval *return_value)` | `bool` | Invoke по present-path |
| `raidkon_fs_dispatch_intercept` | `(const char *internal, zval *args, uint32_t num_args, zval *return_value)` | `bool` | PHP `dispatchInternal` (handler hot path) |

`internal` — имя PHP builtin в нижнем регистре (`file_exists`, `file_get_contents`, …).

---

## 7. Crypt / IO facade

| Символ | Сигнатура | Возврат | Поведение |
|--------|-----------|---------|-----------|
| `raidkon_fs_read_file` | `(zend_string *present_path, zval *contents)` | `zend_result` | `SUCCESS` + string в `contents`; present → resolve → read |
| `raidkon_fs_fopen` | `(zend_string *present_path, const char *mode)` | `php_stream*` | Present-path open; `NULL` при ошибке |

Используется sibling-расширениями и C overrides.

---

## 8. PHP binding (`raidkon_unified_fs_*`)

Тонкая обёртка над `raidkon_fs_*`. Handle-based API передаёт path/iter как `int` (uintptr_t).

### 8.1. Alias

| PHP-функция | C-обёртка | Возврат PHP |
|-------------|-----------|-------------|
| `raidkon_unified_fs_alias_register(string $mount, string $dest): void` | `raidkon_fs_alias_register` | — |
| `raidkon_unified_fs_alias_unregister(string $mount): void` | `raidkon_fs_alias_unregister` | — |
| `raidkon_unified_fs_alias_clear(): void` | `raidkon_fs_alias_clear` | — |
| `raidkon_unified_fs_alias_has(string $mount): bool` | `raidkon_fs_alias_has` | `bool` |
| `raidkon_unified_fs_alias_list(): array` | `raidkon_fs_alias_list` | `list<string>` |
| `raidkon_unified_fs_alias_get(string $mount): ?array` | `raidkon_fs_alias_get` | `?list<string>` |
| `raidkon_unified_fs_alias_resolve(string $path): string` | `raidkon_fs_resolve` | `string` |
| `raidkon_unified_fs_alias_unresolve(string $path): string` | `raidkon_fs_unresolve` | `string` |
| `raidkon_unified_fs_resolve_mount_path(string $path): string` | `raidkon_fs_resolve_mount_path` | `string` |
| `raidkon_unified_fs_normalize_mount_path(string $path): string` | `raidkon_fs_normalize_mount_path` | `string` |
| `raidkon_unified_fs_alias_link_stream(string $stream): void` | `raidkon_fs_alias_link_stream_root` | — |
| `raidkon_unified_fs_matches_mount_or_stream(string $path): bool` | `raidkon_fs_matches_mount_or_stream` | `bool` |
| `raidkon_unified_fs_primary_mount(): ?string` | `raidkon_fs_primary_mount` | `?string` |

### 8.2. Handler registry

| PHP-функция | Возврат |
|-------------|---------|
| `raidkon_unified_fs_handler_register(string $prefix, object $handler, int $priority = 0): void` | — |
| `raidkon_unified_fs_handler_unregister(object $handler): void` | — |
| `raidkon_unified_fs_handler_unregister_by_prefix(string $prefix): void` | — |
| `raidkon_unified_fs_handler_clear(): void` | — |
| `raidkon_unified_fs_handler_has(string $prefix): bool` | `bool` |
| `raidkon_unified_fs_handler_list(): array` | `list<string>` |
| `raidkon_unified_fs_handler_get(string $prefix): ?object` | `?FsInterface` |

### 8.3. Path и tree

| PHP-функция | Возврат | Примечание |
|-------------|---------|------------|
| `raidkon_unified_fs_path_new(string $canonical): int` | `int` | Handle; `0` при ошибке |
| `raidkon_unified_fs_path_release(int $handle): void` | — | |
| `raidkon_unified_fs_path_set_recursive(int $handle, bool $enable): void` | — | |
| `raidkon_unified_fs_path_set_skip_dot_dirs(int $handle, bool $skip): void` | — | |
| `raidkon_unified_fs_path_set_read_mode(int $handle, int $mode): void` | — | `0`–`2` → `PathMode` |
| `raidkon_unified_fs_path_list_children(int $handle): ?array` | `?list<string>` | |
| `raidkon_unified_fs_tree_iter_new(int $pathHandle): int` | `int` | Iter handle |
| `raidkon_unified_fs_tree_iter_release(int $handle): void` | — | |
| `raidkon_unified_fs_tree_iter_valid(int $handle): bool` | `bool` | |
| `raidkon_unified_fs_tree_iter_current(int $handle): ?string` | `?string` | |
| `raidkon_unified_fs_tree_iter_next(int $handle): void` | — | |

### 8.4. Dispatch

| PHP-функция | Возврат | Поведение |
|-------------|---------|-----------|
| `raidkon_unified_fs_invoke(string $internal, array $args): mixed` | `mixed` | `null` если не перехвачено |
| `raidkon_unified_fs_read_file(string $present_path): ?string` | `?string` | Crypt facade |

### 8.5. C → PHP callbacks (глобальные, из `dispatch.inc`)

| Функция | Назначение |
|---------|------------|
| `raidkon_unified_fs_dispatch(string $internal, array $args): mixed` | → `dispatchInternal` |
| `raidkon_unified_fs_invoke_start(string $internal, array $args): mixed` | → `invokeStart` |
| `raidkon_unified_fs_invoke_merge(string $internal, array $args): mixed` | → `invokeMerge` |
| `raidkon_unified_fs_invoke_continue(string $internal, array $args): mixed` | → `invokeContinue` (skip dispatch) |
| `raidkon_unified_ns_bootstrap_virtual(): void` | → `bootstrapFromFsMeta` |

---

## 9. PHP builtin overrides (`raidkon_unified_file_*`)

Зарегистрированы как замена PHP builtins через `zend_register_functions`. Сигнатуры идентичны PHP; маршрут через `raidkon_fs_invoke` / pipeline.

### 9.1. Primary (path-aware, `src/c/fs/func.c`)

| PHP override | Нативный аналог | Dispatch |
|--------------|-----------------|----------|
| `raidkon_unified_file_glob` | `glob` | `invoke_merge` |
| `raidkon_unified_file_realpath` | `realpath` | `invoke_start` |
| `raidkon_unified_file_chdir` | `chdir` | native cwd (vcwd) |
| `raidkon_unified_file_getcwd` | `getcwd` | native cwd |
| `raidkon_unified_file_scandir` | `scandir` | `invoke_start` |
| `raidkon_unified_file_is_file` | `is_file` | path pipeline |
| `raidkon_unified_file_is_dir` | `is_dir` | path pipeline |
| `raidkon_unified_file_file_exists` | `file_exists` | path pipeline |
| `raidkon_unified_file_fnmatch` | `fnmatch` | `invoke_start` |
| `raidkon_unified_file_pathinfo` | `pathinfo` | `invoke_start` |
| `raidkon_unified_file_dirname` | `dirname` | `invoke_start` |
| `raidkon_unified_file_basename` | `basename` | `invoke_start` |

### 9.2. IO manifest (`file_manifest.h` → `file_io.c`)

Регистрируются через `raidkon_unified_file_io_register_functions()`.

**Read / stat / stream:**

`file_get_contents`, `file`, `readfile`, `highlight_file`, `show_source`, `fopen`, `fclose`, `feof`, `fgetc`, `fgets`, `fgetcsv`, `fscanf`, `fread`, `fpassthru`, `ftell`, `fseek`, `rewind`, `fstat`, `stream_get_contents`, `stream_get_meta_data`, `stream_get_line`, `stat`, `lstat`, `filesize`, `filetype`, `filemtime`, `fileatime`, `filectime`, `fileperms`, `fileowner`, `filegroup`, `fileinode`, `is_link`, `readlink`, `linkinfo`, `is_readable`, `is_writable`, `is_executable`, `is_uploaded_file`, `clearstatcache`, `disk_free_space`, `diskfreespace`, `disk_total_space`, `dir`, `opendir`, `readdir`, `closedir`, `rewinddir`, `flock`, `mime_content_type`, `umask`

**Write / mutate:**

`file_put_contents`, `chroot`, `mkdir`, `rmdir`, `unlink`, `rename`, `copy`, `link`, `symlink`, `touch`, `chmod`, `chown`, `chgrp`, `move_uploaded_file`, `tempnam`, `tmpfile`, `fwrite`, `fputs`, `ftruncate`, `fflush`, `fprintf`, `fputcsv`, `fdatasync`, `stream_copy_to_stream`

**Auxiliary** (без path-normalize, `InvokeMeta::AUXILIARY`): stream ops на уже открытом handle — см. `fs/dispatch.inc`.

---

## 10. Прочие символы расширения

### 10.1. Публичное PHP

| Функция | Возврат |
|---------|---------|
| `raidkon\unified\version(): string` | `"0.1.0"` |

### 10.2. Внутреннее (`extension.h`, `file_internal.h`)

Не стабильный внешний контракт:

| Символ | Назначение |
|--------|------------|
| `raidkon_unified_file_register_functions` | Регистрация `raidkon_unified_file_*` |
| `raidkon_unified_file_bootstrap_spl_classes` | Загрузка SPL `.inc` |
| `raidkon_unified_reflection_rinit/mshutdown` | Reflection hooks |
| `raidkon_unified_file_write_policy_mshutdown` | Write policy cleanup |
| `raidkon_unified_ini_auto_bootstrap_enabled` | INI `auto_bootstrap` |
| `raidkon_unified_ini_present_mount` | INI present mount |
| `raidkon_unified_ini_fs_meta_path` | INI fs_meta path |
| `raidkon_unified_fs_invoke_from_execute` | Builtin forward из C execute |
| `raidkon_unified_fs_invoke_zval` | Low-level invoke |
| `raidkon_unified_file_forward_native_fallback` | Fallback к Zend builtin |

---

## 11. Соответствие PHP `PathMode` ↔ C

| PHP `PathMode` | C `raidkon_fs_path_mode_t` | Binding `set_read_mode` |
|----------------|---------------------------|-------------------------|
| `Lazy` | `RAIDKON_FS_MODE_LAZY` | `0` |
| `LoadFirstCall` | `RAIDKON_FS_MODE_LOAD_FIRST_CALL` | `1` |
| `LoadNow` | `RAIDKON_FS_MODE_LOAD_NOW` | `2` |

---

## 12. InvokeMeta: builtins с явной нормализацией

Синхронизировано с `fs/dispatch.inc` и `file_manifest.h`.

| `internal` | Dispatch kind | Path slots |
|------------|---------------|------------|
| `glob` | merge | `[0]` pattern |
| `realpath`, `scandir`, `is_file`, `is_dir`, `file_exists`, `chdir`, `pathinfo`, `dirname`, `basename` | start | `[0]` path |
| `fnmatch` | start | `[0]` pattern, `[1]` path |
| `clearstatcache` | start | `[1]` path |
| `copy`, `rename`, `link`, `symlink`, `move_uploaded_file` | start | `[0]`, `[1]` path |
| прочие path builtins | start | `[0]` path (default) |
| stream/auxiliary | — | без path normalize |
