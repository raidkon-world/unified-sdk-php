# raidkon-unified/sdk/php — reference PHP (`reference/php-inc/`)

**Не загружается в runtime.** Эталон контрактов `raidkon\unified\*` для cross-SDK и генерации stubs.

См. [`../reference/README.md`](../reference/README.md).

## Структура (зеркало namespace)

```
reference/php-inc/
├── async/         # raidkon\unified\async (интерфейсы, sleep, timeout)
├── exceptions/    # raidkon\unified\exceptions (+ fs\, exec\)
├── exec/          # raidkon\unified\exec (Execute, парсер, registry)
├── fs/            # raidkon\unified\fs + provider/ufsr
├── http/
├── polyfill/      # raidkon\unified\polyfill\{async,fs,stream,exec,http}
└── stream/        # raidkon\unified\stream (публичные контракты)
```

C Service Bridge: `src/c/service_bridge/` (namespace `serviceBridge`).

## Runtime (C-only)

Оркестрация RINIT: `src/c/bootstrap.c` — по умолчанию символы из C MINIT, без компиляции `reference/php-inc/`. Legacy: `RAIDKON_UNIFIED_INC_LEGACY=1` — компиляция `.inc` из `extension_dir`.

| Подсистема | C bootstrap | reference/php-inc (эталон) |
|------------|-------------|----------------------------|
| stream | `src/c/stream/bootstrap.c` | `stream/`, `polyfill/stream/` |
| async | `src/c/async/bootstrap.c` | `async/`, `polyfill/async/` |
| fs | `src/c/fs/bootstrap.c` | `fs/`, `polyfill/fs/`, `fs/provider/ufsr/` |
| exec | `src/c/exec/bootstrap.c` | `exec/`, `polyfill/exec/` |

## Ключевые модули (reference)

| Путь | Роль |
|------|------|
| `fs/Path.inc`, `Entity.inc`, `Finder.inc` | OOP FS API |
| `fs/AliasRegistry.inc`, `FsRegistry.inc` | реестры |
| `polyfill/fs/dispatch.inc`, `func.inc` | builtin dispatch |
| `fs/provider/ufsr/UfsrFs.inc` | UFSR backend (reference) |
| `exec/ExecuteRegistry.inc` | exec dispatch |
| `polyfill/async/Promise.inc` | Fiber async (reference) |

## C (`src/c/`)

| Подсистема | Каталог | Роль |
|------------|---------|------|
| FS | `src/c/fs/` | alias, registry, overrides, invoke, binding |
| Stream | `src/c/stream/` | `php_stream_ops`, binding |
| Exec | `src/c/exec/` | exec overrides |
| Service bridge | `src/c/service_bridge/` | Client/Server, wire |
| Async wire | `src/c/async/` | internal wire-state (`__st_wire_*`) |

Публичный C API для sibling: `src/c/fs/api.h` — [c-api.md](c-api.md).

## Сборка

```bash
cd ext/raidkon-unified/sdk/php
./scripts/build.sh
```

Артефакты: `.build/out/`, `.build/dist/raidkon_unified.so`.

Полная документация: [README.md](README.md). Polyfill: [polyfill.md](polyfill.md). План: [migrate.md](migrate.md).
