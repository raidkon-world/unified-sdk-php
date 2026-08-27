# Unified C — перехваты и binding

Инвентаризация C-слоя **raidkon_unified**.

**Источники правды в коде:**

| Файл | Содержимое |
|------|------------|
| `php/src/c/exec/exec_manifest.h` | Список перехватываемых exec builtins |
| `php/src/c/exec/exec_override.c` | Установка exec overrides |
| `php/src/c/fs/api.h` | Публичный C API для sibling-расширений |

**Связанные документы:**

- [c-api.md](c-api.md) — справочник символов `raidkon_fs_*` / `raidkon_unified_fs_*`
- [architecture.md](../../../docs/fs/architecture.md) — архитектура FS
- [php-api-inner.md](php-api-inner.md) — PHP dispatch и bootstrap
- [polyfill.md](polyfill.md) — polyfill `raidkon\unified\polyfill\fs\*`

---

## 1. Архитектура подсистем

Расширение `raidkon_unified` (см. `extension.c`):

| Подсистема | Каталог | Роль |
|------------|---------|------|
| **FS** | `src/c/fs/` | alias/handler registry, dispatch, native Fs, `orig_handlers.c` |
| **Stream** | `src/c/stream/` | `php_stream_ops` для `StreamInterface` / `DirectoryStreamInterface` |
| **Exec** | `src/c/exec/` | Перехват exec/proc builtins |
| **Socket bridge** | `src/c/service_bridge/` | Service Bridge (`serviceBridge` namespace), wire msgpack |

Глобальные FS overrides (`stat`, `fopen`, …) и `file://` hooks устанавливаются отдельным sibling-расширением opcache runtime; dispatch после перехвата идёт в unified `fs/dispatch.c` → `fs/invoke.c`.

---

## 2. Перехват internal PHP-функций (Exec)

`exec/exec_override.c`, макрос `RAIDKON_UNIFIED_EXEC_MANIFEST_FUNCS` из `exec/exec_manifest.h`.

**12 функций:**

`exec`, `system`, `shell_exec`, `passthru`, `proc_open`, `popen`, `proc_close`, `proc_get_status`, `proc_terminate`, `proc_nice`, `escapeshellarg`, `escapeshellcmd`

Цепочка: C override → `raidkon\unified\polyfill\exec\{func}()` → `InvokeMeta::forward()` → fallback на оригинал.

---

## 3. C-классы (zend_register_internal_class)

### 3.1. Native FS handler — `fs/native_class.c`

**`raidkon\unified\fs\handler\native\Fs`** — disk I/O через `raidkon_unified_orig_call` (оригинальные Zend handlers до override):

`getRootDir`, `isOwn`, `entities`, `clearCache`, `getInfo`, `getContent`, `putContent`, `open`, `hash`, `setChmod`, `setChown`, `setChgrp`, `touch`, `unlink`, `mkdir`, `rmdir`, `renameTo`, `copyTo`, `linkTo`, `symlinkTo`, `realpath`, `isUpload`, `moveUpload`, `diskFreeSpace`, `diskTotalSpace`, `isBuffering`, `startBuffering`, `stopBuffering`, `initRegistryFiles`

**`raidkon\unified\fs\handler\native\EntityInfo`** — обёртка native stat/path:

`getPath`, `exists`, `isFile`, `isDir`, `isLink`, `isReadable`, `isWritable`, `isExecutable`, `getSize`, `getType`, `getMimeContentType`, `getModificationTime`, `getAccessTime`, `getMetadataChangeTime`, `getPerms`, `getOwner`, `getGroup`, `getInode`, `getStat`, `getLstat`, `getLinkTarget`, `getLinkInfo`

### 3.2. Service bridge — `service_bridge/binding.c`

Namespace `raidkon\unified\serviceBridge\`:

| Класс | Методы |
|-------|--------|
| `Client` | `__construct`, `send`, `call`, `await` |
| `Server` | `__construct`, `onEvent`, `loop`, `close` (`events` — private) |
| `ServerOption`, `ClientOption` | `__construct` |
| `EventNewMessage` | `data` |
| `EventNewCall` | `data`, `isCanceled`, `resolve`, `reject` |
| `SocketException` | (extends `Exception`) |

Реализации Promise (runtime — C MINIT; reference): `raidkon\unified\polyfill\async\Promise` / `CallPromise` (`reference/php-inc/polyfill/async/`). Интерфейсы — `reference/php-inc/async/interfaces/`. Wire-state: `src/c/async/promise.c` (internal `__st_wire_*`).

---

## 4. Зарегистрированные C PHP-функции (binding)

### 4.1. Глобальные

| PHP-функция | Файл | Назначение |
|-------------|------|------------|
| `raidkon\unified\version()` | `extension.c` | Версия расширения |
| `raidkon_unified_fs_native($internal, $args)` | `fs/binding.c` | Вызов pre-override internal из userland |
| `raidkon_unified_fs_registry_files_init_apply($fs, $registry)` | `fs/registry_files_init.c` | C-порт `RegistryFilesInit::apply` |
| `raidkon_unified_exec_native($internal, $args)` | `exec/exec_binding.c` | То же для exec |
| `__st_server_poll_internal()` | `service_bridge/binding.c` | Внутренний poll сервера |

### 4.2. `raidkon\unified\fs\handler\alias\*` — `fs/binding.c`, `fs/alias.c`

`register`, `unregister`, `clear`, `has`, `list`, `get`, `resolve`, `present`

### 4.3. `raidkon\unified\fs\handler\path\*`

`absolute`, `normalize`, `matches_mount_or_stream`

### 4.4. `raidkon\unified\fs\handler\registry\*` — `fs/registry.c`

`register`, `unregister`, `unregisterByPrefix`, `clear`, `has`, `get`, `list`, `resolve`, `native`

### 4.5. `raidkon\unified\fs\handler\native\iterator\*` — `fs/binding.c`, `fs/tree.c`

`create`, `release`, `valid`, `current`, `next` — C composite tree iterator (handle = `uintptr_t`).

### 4.6. `raidkon\unified\polyfill\stream\createResource()` — `stream/stream_binding.c`

Оборачивает `StreamInterface` / `DirectoryStreamInterface` / `SocketStreamInterface` в `php_stream` resource (`stream/stream_ops.c`).

**Virtual `opendir()`** (с 2026-06-30, вместо удалённого `fake_dir.c`):

```text
opendir(path) → InvokeMeta::dispatchOpendir()
  → EntityDirectoryStream (spl_dir_entries)
  → DirectoryProxyStream::of(...)
  → toResource() → raidkon_unified_directory_stream_ops
readdir / closedir / rewinddir — нативный PHP на этом resource
```

PHP: `reference/php-inc/polyfill/stream/EntityDirectoryStream.inc` (эталон); bootstrap: `fs/bootstrap.c` (до `invoke.inc`).

---

## 5. Stream ops (C runtime)

`stream/stream_ops.c` — реализации `php_stream_ops`:

| Ops | Интерфейс | Операции |
|-----|-----------|----------|
| `raidkon_unified_io_stream_ops_seekable` | `StreamInterface` | read, write, flush, seek, stat, set_option |
| `raidkon_unified_io_stream_ops_non_seekable` | `StreamInterface` | то же без seek |
| `raidkon_unified_directory_stream_ops` | `DirectoryStreamInterface` | чтение каталога как stream |

Дополнительно: poll-pipe для `stream_select` на IO-стримах.

---

## 6. C runtime API (внутренний)

Модули `src/c/fs/` без прямого PHP binding (см. [c-api.md](c-api.md)):

| Модуль | Роль |
|--------|------|
| `alias.c` | mount ↔ stream, `resolve`, `normalize`, `present` |
| `registry.c` | prefix → `FsInterface` handler |
| `native.c` | singleton native handler |
| `path.c` | `raidkon_fs_path_t` handles |
| `tree.c` | composite directory iterator |
| `invoke.c` | вызов методов PHP-handler из C |
| `dispatch.c` | `raidkon_unified_fs_invoke_meta_forward_args` |
| `forward.c` | entry/bypass override pipeline |
| `write_policy.c` | политика записи |
| `orig_handlers.c` | fallback на нативный PHP |

Публичный заголовок для sibling `.so`: `src/c/fs/api.h`.

---

## 7. RINIT bootstrap

`bootstrap.c` → при каждом request:

**По умолчанию (C-only):** ранний выход — символы уже зарегистрированы в C MINIT; `.inc` не компилируются.

**Legacy (`RAIDKON_UNIFIED_INC_LEGACY=1`):** компиляция `.inc` из `extension_dir` в порядке:

```text
stream interfaces
  → fs core (interfaces, Path, Entity, Finder, …)
  → polyfill SPL (invoke, func, SplFileObject, DirectoryIterator, …)
  → providers (ufsr)
  → stream handlers (ProxyStream, StreamWrapper, …)
  → exec stack (parser, ExecuteRegistry, polyfill/exec/func.inc)
```

Списки модулей: `fs/bootstrap.c`, `stream/bootstrap.c`, `exec/bootstrap.c`.

Порядок MINIT подсистем (`extension.c`): FS → Exec → Stream → Socket bridge.

### 7.1. C-only RINIT (по умолчанию)

Цель: `.so`-only релиз — в `extension_dir` только `.so`, без `raidkon-unified-*-php-inc.tar.gz`.

Legacy-переключатель: `RAIDKON_UNIFIED_INC_LEGACY=1` (компиляция `.inc` из `extension_dir` при RINIT; в CI/bootstrap-тестах по умолчанию выключено).

**Ранний выход RINIT** (`bootstrap.c`): `ExecuteRegistry` уже в symbol table **или** (`core_c_ready`: `FsInterface` + `LockOperation` + `Promise` из C MINIT) при отсутствии `INC_LEGACY`.

| Подсистема | C MINIT (без inc) | Всё ещё нужен inc при legacy RINIT | Блокирует dispatch |
|------------|-------------------|-------------------------------------|--------------------|
| **async** | классы, `await`, combinators stub | — | нет |
| **http** | классы, `fetch()`, transport | — | нет |
| **stream** | enums, interfaces, `EntityDirectoryStream`, proxy/polyfill classes, `toResource`, `stream_select`, wrapper, overrides | `func_internal.inc` (вспомогательные `isSelectInterrupted` и др. — в C инлайн внутри `stream_select`) | нет |
| **fs SPL** | interfaces, Path, Entity, Finder, registries, iterators, polyfill SPL classes | — | нет |
| **fs polyfill dispatch** | `InvokeMeta`, `raidkon_unified_fs_invoke_*`, `polyfill\fs\{stat,fopen,…}` (`invoke_meta.c`, `func.c`) | — | нет |
| **exec** | enums, interfaces, parser, models, process, `ExecuteRegistry`, `polyfill\exec\{exec,system,…}` | polyfill exec aux (`NativeProxy`, `PopenRegistry`, …) — только при `INC_LEGACY=1` без полного C MINIT | нет |
| **UFSR** | wire/format/image/fs/mutator/content_stream в C | reference PHP writers/readers в `reference/php-inc/fs/provider/ufsr/` | частично |

**Release-путь (future-0.1.0+)**

1. **`.so`-only** (по умолчанию в CI): GitHub Release публикует `raidkon-unified-<ver>.so` и `raidkon-unified.alpine.<ver>.so`; UFSR suite 619/619 (`php tests/ufsr/run-tests.php`).
2. **Cross-SDK / IDE**: `reference/php-inc/` в репозитории — эталон контрактов; stubs генерируются через `scripts/generate-stubs.php`. Legacy `*-php-inc.tar.gz` (до v1.0.12) — только для старых downstream.
3. **`RAIDKON_UNIFIED_INC_LEGACY=1`**: legacy RINIT с компиляцией `.inc` из `extension_dir` (dev/отладка).

**config.m4:** без `polyfill_stubs.c` / `ufsr_stubs.c` — реальные модули `spl/fs/polyfill/*`, `fs/ufsr/*`.

**Следующие шаги**

1. UFSR opt-in PHP в C или отдельный пакет.
2. Экспорт `polyfill\stream\isSelectInterrupted` и прочих `func_internal` в C (сейчас инлайн, inc остаётся для legacy RINIT).
3. Обновить downstream (`fetch-release-deps.sh` в codeguard*), если ещё ожидают `*-php-inc.tar.gz`.

---

## 8. php.ini (C)

| Ключ | Подсистема | Файл |
|------|------------|------|
| `fs.alias.name`, `fs.alias.dest` | авто-регистрация alias | `fs/fs_ini.c` |
| `fs.chdir` | present mount | `fs/fs_ini.c` |
| `fs.auto_bootstrap` | RINIT alias bootstrap | `fs/fs_ini.c` |
| `exec.auto_registration_default_parser` | авто shell-парсер | `exec/exec_ini.c` |
| `raidkon.unified.service_bridge.ping_interval` | service bridge | `service_bridge/socket_bridge_ini.c` |

---

## 9. Сводная таблица

| Категория | Количество |
|-----------|------------|
| Exec internal overrides | 12 |
| C PHP binding functions | ~35 |
| Native C classes (FS) | 2 |
| Socket bridge classes | ~8 |
| `php_stream_ops` | 3 |

---

## 10. Что не патчится в unified C

- Polyfill-функции `raidkon\unified\polyfill\fs\{name}` — только PHP bootstrap (`polyfill/fs/func.inc`).
- Бизнес-логика UFSR — C в `src/c/fs/ufsr/`; эталон PHP — `reference/php-inc/fs/provider/ufsr/`.
- Публичный OOP API (`Path`, `Finder`, `FsRegistry`) — PHP inc, не C overrides.
- Глобальные FS builtins и `file://` hooks — вне `raidkon_unified` (opcache runtime sibling).

---

## 11. Добавление exec-перехвата

1. Добавить строку в `exec/exec_manifest.h`.
2. Добавить polyfill в `polyfill/exec/func.inc`.

Для FS builtins: макрос в `fs/manifest.h` + polyfill в `polyfill/fs/func.inc` + маршрут в `invoke.inc`; пересборка opcache runtime sibling.
