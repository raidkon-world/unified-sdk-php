# raidkon-unified/sdk/php — исходники (`src/inc/`)

Структура каталогов соответствует PHP namespace `raidkon\unified\*`.

```
src/
├── c/                 # C-расширение (PHP module)
├── config.m4          # autoconf для расширения
└── inc/
    ├── async/         # raidkon\unified\async (интерфейсы, sleep, timeout)
    ├── exceptions/    # raidkon\unified\exceptions (+ fs\, exec\)
    ├── exec/          # raidkon\unified\exec (Execute, парсер, registry)
    ├── fs/            # raidkon\unified\fs + provider/ufsr, provider/phar
    ├── polyfill/      # raidkon\unified\polyfill\{async,fs,stream,exec}
    └── stream/        # raidkon\unified\stream (публичные контракты)
```

C Service Bridge: `src/c/service_bridge/` (namespace `serviceBridge`, не `socket_bridge`).

## Bootstrap RINIT

Оркестрация: `src/c/bootstrap.c` — порядок см. [polyfill.md](polyfill.md).

| Подсистема | C bootstrap | inc |
|------------|-------------|-----|
| stream | `src/c/stream/bootstrap.c` | `stream/`, `polyfill/stream/` |
| async | `src/c/async/bootstrap.c` | `async/`, `polyfill/async/` |
| fs | `src/c/fs/bootstrap.c` | `fs/`, `polyfill/fs/`, `fs/provider/ufsr/` |
| exec | `src/c/exec/bootstrap.c` | `exec/`, `polyfill/exec/` |

При установке `src/inc/` копируется в `extension_dir` **с сохранением подпапок**.

## Ключевые модули inc

| Путь | Роль |
|------|------|
| `fs/Path.inc`, `Entity.inc`, `Finder.inc` | OOP FS API |
| `fs/AliasRegistry.inc`, `FsRegistry.inc` | реестры |
| `polyfill/fs/dispatch.inc`, `func.inc` | builtin dispatch |
| `fs/provider/ufsr/UfsrFs.inc` | UFSR backend |
| `exec/ExecuteRegistry.inc` | exec dispatch |
| `polyfill/async/Promise.inc` | Fiber async |

## C (`src/c/`)

| Подсистема | Каталог | Роль |
|------------|---------|------|
| FS | `src/c/fs/` | alias, registry, overrides, invoke, binding |
| Stream | `src/c/stream/` | `php_stream_ops`, binding |
| Exec | `src/c/exec/` | exec overrides |
| Service bridge | `src/c/service_bridge/` | Client/Server, wire |
| Async wire | `src/c/async/` | internal wire-state (`__st_wire_*`) для polyfill Promise |

Публичный C API для sibling: `src/c/fs/api.h` — [c-api.md](c-api.md).

## Сборка

```bash
cd ext/raidkon-unified/sdk/php
./scripts/build.sh
```

Артефакты: `.build/out/`, `.build/dist/raidkon_unified.so`.

Полная документация: [README.md](README.md). Polyfill: [polyfill.md](polyfill.md). План: [migrate.md](migrate.md).
