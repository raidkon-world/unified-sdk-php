# Polyfill — канонический индекс (`raidkon\unified\polyfill\*`)

Временные polyfill-слои PHP SDK: подмена PHP builtins и **реализация контрактных интерфейсов** (в т.ч. `PromiseInterface`), пока C/native binding не закрывает остальные разделы (fs, stream, exec). **Async:** polyfill `Promise` — целевая реализация интерфейса, а не «временная копия до появления `async\Promise`».

Тот же принцип на других языках: Go/Python/TS используют shim-пакеты и asyncio/runtime-адаптеры до нативной реализации контракта — см. их `polyfill.md`.

**Общие контракты:** [`../../../docs/README.md`](../../../docs/README.md).

---

## Роль polyfill в стеке

```text
  Global contract (docs/fs, async, stream, exec, …)
           │
           ▼
  Публичный OOP API (`raidkon\unified\{fs,exec,stream,async}`)
           │
           ▼
  C binding (`src/c/`) — целевой нативный слой
           │
           ▼  пока контракт не закрыт
  Polyfill (`raidkon\unified\polyfill\*`) — временный маршрут
```

| Слой | Namespace | Кто вызывает | Судьба |
|------|-----------|--------------|--------|
| OOP API | `raidkon\unified\fs`, `exec`, `stream`, `async` | Application-код | остаётся |
| **Polyfill** | `raidkon\unified\polyfill\{fs,exec,stream,async}` | C overrides, legacy-код, внутренние адаптеры | **удаляется** по мере закрытия пробелов в [migrate.md](migrate.md) |
| C binding | `raidkon_unified_*` | Расширение, sibling `.so` | расширяется до полного контракта |

Polyfill **не дублирует** публичный OOP API: он повторяет семантику нативных PHP builtins (`false`/warning на ошибке FS-op), пока вызов не прошёл через `Path`/`Entity` (throw / `Rule::mute` → `null`). См. [php-api-public.md#политика-ошибок](php-api-public.md#политика-ошибок).

Polyfill-реализация **не освобождает** другие языки от тех же контрактов: fs, ufsr, exec обязательны в Go/Python/TS так же, как async и stream.

---

## Карта namespace

| Namespace | Назначение | Исходники | Статус | До закрытия контракта |
|-----------|------------|-----------|--------|------------------------|
| `polyfill\fs` | ~50 MINIT builtin-функций + SPL-обёртки | `src/inc/polyfill/fs/`, `src/c/fs/func.c` + `io.c` | ✅ работает | 📋 имена OOP → `Entity` / `EntityInfo` ([migrate.md](migrate.md)) |
| `polyfill\async` | **Реализация** `PromiseInterface` / `CallPromiseInterface`: Fiber EventLoop, `Promise`, `await()`, `async()` | `src/inc/polyfill/async/` | ✅ работает | 📋 комбинаторы как функции `async\{all,…}`; убрать публичные C-классы `async\Promise` из namespace контракта |
| `polyfill\stream` | Адаптеры `php_stream` ↔ `StreamInterface` | `src/inc/polyfill/stream/` | ✅ работает | снимается, когда C stream ops покрывают весь контракт |
| `polyfill\exec` | Builtin-перехваты `exec`, `proc_*`, … | `src/inc/polyfill/exec/` | ✅ работает | снимается после полного C/exec registry parity |

SPL-shim'ы FS живут в `polyfill\fs` (классы `SplFileInfo`, `DirectoryIterator`, …), не в глобальном SPL.

---

## Bootstrap (порядок RINIT)

Оркестрация: `src/c/bootstrap.c` → `raidkon_unified_bootstrap_spl_classes()`.

```
1. stream interfaces     (src/c/stream/bootstrap.c — фаза interfaces)
2. async                 (src/c/async/bootstrap.c)
3. fs core + polyfill fs + ufsr provider  (src/c/fs/bootstrap.c)
4. stream handlers       (src/c/stream/bootstrap.c — фаза handlers)
5. exec + polyfill exec  (src/c/exec/bootstrap.c)
```

`.inc` компилируются в рантайме из `extension_dir` (копия `src/inc/` при установке). См. [inc-README.md](inc-README.md).

### `polyfill\fs` — модули bootstrap

`src/c/fs/bootstrap.c`, слой `layer_polyfill_spl[]`:

- `SplSupport.inc`, traits → `Directory.inc`, `invoke.inc`, `dispatch.inc`, `func.inc`
- SPL-классы: `SplFileInfo`, `SplFileObject`, `DirectoryIterator`, `FilesystemIterator`, `RecursiveDirectoryIterator`
- `EntityDirectoryStream.inc` (мост к `polyfill\stream`)

Регистрация C-функций: `raidkon_unified_file_register_functions()` в `src/c/fs/func.c` — макрос `RAIDKON_UNIFIED_FS_FE` → `raidkon\unified\polyfill\fs\{имя}`. Манифест: `src/c/fs/manifest.h`.

### `polyfill\async` — модули bootstrap

`src/c/async/bootstrap.c`:

| Файл | Символы |
|------|---------|
| `EventLoop.inc` | планировщик Fiber |
| `Promise.inc` | executor-Promise, статические `allSettled`, `race` |
| `await.inc`, `async.inc` | синтаксический sugar для Fiber |
| `async/sleep.inc`, `async/timeout.inc` | функции `raidkon\unified\async\{sleep,timeout}` |

Публичные интерфейсы `raidkon\unified\async\*` загружаются **до** polyfill (тот же bootstrap).

### `polyfill\stream` — модули bootstrap

Две фазы в `src/c/stream/bootstrap.c`:

- **interfaces:** enums, `BaseStreamInterface`, `StreamInterface`, `DirectoryStreamInterface`, …
- **handlers:** `ResourceStream`, `StreamWrapper`, `ProxyNativeStream`, `bootstrap.inc` (регистрация `raidkonunified://`)

Публичные типы `raidkon\unified\stream\*` — в `src/inc/stream/` (не polyfill).

### `polyfill\exec` — модули bootstrap

Конец цепочки `src/c/exec/bootstrap.c`:

- `polyfill/exec/streamsFromProcArray.inc`
- `polyfill/exec/phpControlledProcessLauncher.inc`
- `polyfill/exec/invoke.inc`, `func.inc`

C overrides: `src/c/exec/exec_override.c`, манифест `exec_manifest.h` (12 builtins).

---

## Детали по подсистемам

### 1. `polyfill\async` ✅ — реализация `PromiseInterface`

| Компонент | Реализация | Тесты |
|-----------|------------|-------|
| `EventLoop` | Fiber schedule + pump | `tests/async/polyfill_deferred_start.php` |
| `Promise` | `polyfill/async/Promise.inc` — **единственная** целевая реализация `PromiseInterface` | `tests/async/polyfill_concurrent.php` |
| `await()`, `async()` | `await.inc`, `async.inc` | те же |
| `sleep()`, `timeout()` | `async/sleep.inc`, `async/timeout.inc` (возвращают `PromiseInterface`) | socket_bridge integration |

**Контракт vs код:**

| Слой | Namespace | Содержимое |
|------|-----------|------------|
| Контракт | `raidkon\unified\async\interfaces\` | `PromiseInterface`, `CallPromiseInterface` |
| Контракт | `raidkon\unified\async\` | функции `sleep`, `timeout`, `all`, …; исключения |
| **Реализация** | `raidkon\unified\polyfill\async\` | класс `Promise`, Fiber loop |
| Wire (internal) | `src/c/async/promise.c` | `__st_wire_*` для polyfill `Promise` / `CallPromise` |

См. [migrate.md](migrate.md) § Async.

### 2. `polyfill\fs` ✅

- Dispatch: `polyfill/fs/dispatch.inc`, `invoke.inc` → `FsRegistry`
- SPL: наследуют нативные SPL, переопределяют path-aware методы

**Справочник сигнатур.** Источник истины: `src/inc/polyfill/fs/func.inc` (тела), `src/c/fs/manifest.h` (группы C-forward), `src/c/fs/func.c` (path-pipeline). Семантика совпадает с одноимёнными PHP builtins; при ошибке — `false`/warning (см. [php-api-public.md#политика-ошибок](php-api-public.md#политика-ошибок)).

| Группа | Функции |
|--------|---------|
| Path / cwd | `glob`, `realpath`, `chdir`, `getcwd`, `scandir`, `is_file`, `is_dir`, `file_exists`, `fnmatch`, `pathinfo` |
| Read | `file_get_contents`, `file`, `readfile`, `highlight_file`, `show_source`, `fopen`, `stat`, `lstat`, `filesize`, `filetype`, `filemtime`, `fileatime`, `filectime`, `fileperms`, `fileowner`, `filegroup`, `fileinode`, `is_link`, `readlink`, `linkinfo`, `is_readable`, `is_writable`, `is_executable`, `disk_free_space`, `diskfreespace`, `disk_total_space`, `dir`, `opendir`, `readdir`, `closedir`, `rewinddir`, `mime_content_type` |
| Write (path) | `file_put_contents`, `chroot`, `mkdir`, `rmdir`, `unlink`, `rename`, `copy`, `link`, `symlink`, `touch`, `chmod`, `chown`, `chgrp`, `tempnam` |

**SPL-классы** (`src/inc/polyfill/fs/Spl*.inc`):

| Класс | Базовый класс | Примечание |
|-------|---------------|------------|
| `SplFileInfo`, `SplFileObject` | `\SplFileInfo`, `\SplFileObject` | path-aware методы |
| `DirectoryIterator`, `FilesystemIterator`, `RecursiveDirectoryIterator` | одноимённые SPL | `current()` → `SplFileInfo` |
| `Directory` | — | обёртка над `dir()`, не SPL |

📋 **План:** выровнять имена OOP-типов с глобальными контрактами (`Entity` / `EntityInfo` вместо `PathEntity` / `PathInfo` в публичной документации) — см. [migrate.md](migrate.md).

### 3. `polyfill\stream` ✅

Внутренний слой; application-код использует `raidkon\unified\stream\StreamInterface`.

| Артефакт | Путь |
|----------|------|
| Wrapper | `raidkonunified://` — `polyfill/stream/StreamWrapper.inc` |
| Resource bridge | `toResource.inc`, `ResourceStream.inc` |
| Proxy | `ProxyNativeStream.inc`, `DirectoryProxyStream.inc` |

Контракт: [`../../../docs/stream/README.md`](../../../docs/stream/README.md).

### 4. `polyfill\exec` ✅

Polyfill-функции `raidkon\unified\polyfill\exec\*` делегируют в `ExecuteRegistry` / `invoke.inc`. Публичный API — `raidkon\unified\exec\Execute`, `ExecuteRegistry`, парсер команд (`src/inc/exec/`).

Контракт: [`../../../docs/exec/README.md`](../../../docs/exec/README.md).

### 5. SPL shims (`polyfill\fs`) ✅

| Класс | Базовый класс |
|-------|---------------|
| `SplFileInfo`, `SplFileObject` | `\SplFileInfo`, `\SplFileObject` |
| `DirectoryIterator`, `FilesystemIterator`, `RecursiveDirectoryIterator` | одноимённые SPL |
| `Directory` | обёртка над `dir()` (не SPL) |

---

## Статус сводка

| Область | Polyfill сейчас | Контракт закрыт? | Следующий шаг |
|---------|-----------------|------------------|---------------|
| FS builtins + SPL | ✅ | ⚠️ частично | OOP-имена `Entity` / `EntityInfo`; затем сократить dispatch через polyfill |
| async Fiber polyfill | ✅ | ⚠️ частично | функции `async\{all,…}`; убрать C-классы `async\Promise` из публичного API |
| stream adapters | ✅ | ✅ | держать до parity C `stream_ops.c` с [`stream/`](../../../docs/stream/README.md) |
| exec builtins polyfill | ✅ | ✅ | держать до полного C override parity |
| `async\all/allSettled/any/race` как **функции** namespace | stub в `async/functions.inc` | ❌ | реализовать в inc или C; убрать public static на C `Promise` |
| Единый `PromiseInterface` (polyfill + wire) | два класса | ❌ | выровнять ожидание с [`promise.md`](../../../docs/async/promise.md) |

---

## Связанные документы

| Документ | Содержание |
|----------|------------|
| [php-api-public.md](php-api-public.md) | OOP `raidkon\unified\fs`, `exec` |
| [php-api-inner.md](php-api-inner.md) | dispatch, `invokeStart`, C-binding |
| [c-api.md](c-api.md) | `raidkon_fs_*`, overrides |
| [migrate.md](migrate.md) | пробелы PHP ↔ global docs |
| [drop.md](drop.md) | статус соответствия (legacy снят) |
