# raidkon-unified/sdk/php — документация

Реализация на **PHP**: расширение `raidkon_unified`, C-слой, polyfill, UFSR provider.

**Канонические контракты:** [`../../../docs/README.md`](../../../docs/README.md) — все шесть разделов (fs, ufsr, socket-bridge, async, stream, exec) **обязательны для каждого языка** SDK (PHP, Go, Python, TypeScript). PHP не исключение: расхождения с контрактом — пробелы, а не «готово только для PHP».

## Навигация SDK

| Документ | Описание |
|----------|----------|
| [migration.md](migration.md) | **Репозиторий unified-php 1.0.0** — вынос из monorepo, submodule, CI, версионирование, HTTP fetch, интеграция |
| [polyfill.md](polyfill.md) | Временные polyfill-слои (`async`, `fs`, `stream`, `exec`, SPL) — до полного соответствия C/native контракту |
| [migrate.md](migrate.md) | План выравнивания PHP ↔ global docs (fs, ufsr, socket-bridge, async, stream, exec) |
| [drop.md](drop.md) | Статус соответствия (legacy снят) |

## PHP API

| Документ | Содержание |
|----------|------------|
| [php-api-public.md](php-api-public.md) | **Userland API** — OOP `raidkon\unified\fs` (`Path`, `Finder`, реестры), `exec`, исключения, `version()` |
| [polyfill.md](polyfill.md) | **Polyfill** — `raidkon\unified\polyfill\*` (async, fs, stream, exec); справочник FS builtins |
| [php-api-inner.md](php-api-inner.md) | **Внутреннее** — dispatch (`invokeStart`), C-binding (`raidkon_unified_fs_*`), INI/bootstrap, `@internal` |

NS-dispatch API вынесен в архив [`php-unified-ns-concept/README.md`](../../php-unified-ns-concept/README.md) и здесь не описывается.

## C (расширение PHP)

| Документ | Описание |
|----------|----------|
| [c-api.md](c-api.md) | `raidkon_fs_*`, `raidkon_unified_fs_*` |
| [c-patches.md](c-patches.md) | Перехваты exec/stream, binding, bootstrap |

## Исходники

| Документ | Описание |
|----------|----------|
| [inc-README.md](inc-README.md) | Карта `reference/php-inc/`, `src/c/` |
| [zip.md](zip.md) | Zip/libzip на UfsrFs mount (план, PHP/C) |

Исходники: [`../reference/php-inc/`](../reference/php-inc/), [`../src/c/`](../src/c/).

## Статус vs глобальные разделы

Сводка по [`../../../docs/README.md`](../../../docs/README.md). Детали расхождений — [migrate.md](migrate.md).

| Раздел | Глобальный контракт | PHP SDK сейчас | Примечание |
|--------|:-------------------:|:--------------:|------------|
| [FS](../../../docs/fs/README.md) | ✅ | ⚠️ частично | dispatch, реестры, polyfill builtins ✅; имена `Entity` / `EntityInfo` — 📋 |
| [UFSR](../../../docs/ufsr/README.md) | ✅ | ✅ | backend + тесты |
| [Socket bridge](../../../docs/socket-bridge/README.md) | ✅ | ✅ | wire, Client, `Server.onEvent` + `loop()`, polyfill Promise/CallPromise |
| [Async](../../../docs/async/README.md) | ✅ | ✅ | `PromiseInterface` / `CallPromiseInterface`, `async\{all,…}`, `sleep`/`timeout` |
| [Stream](../../../docs/stream/README.md) | ✅ | ✅ | интерфейсы, proxy, FS/exec bridge ✅ |
| [Exec](../../../docs/exec/README.md) | ✅ | ✅ | `Execute`, registry, builtin overrides ✅; устаревшие имена в коде — 📋 |

Легенда: ✅ соответствует контракту · ⚠️ работает, но API/семантика расходятся · 📋 зафиксировано в контракте, в PHP ещё не реализовано или только заглушка.

**Важно:** отсутствие fs / ufsr / exec в Go, Python или TypeScript — текущий пробел этих SDK, а не освобождение от контракта. PHP лишь опережает по реализации части разделов; оставшиеся 📋/⚠️ в PHP — такие же задачи выравнивания, как у других языков.

## Соответствие global docs → namespace

| Global раздел | PHP namespace | Документ SDK |
|---------------|---------------|--------------|
| [fs](../../../docs/fs/README.md) | `raidkon\unified\fs` | [php-api-public.md](php-api-public.md), [polyfill.md](polyfill.md) |
| [ufsr](../../../docs/ufsr/README.md) | `fs\provider\ufsr` | `reference/php-inc/fs/provider/ufsr/` (reference) |
| [socket-bridge](../../../docs/socket-bridge/README.md) | `raidkon\unified\serviceBridge` | [migrate.md](migrate.md) |
| [async](../../../docs/async/README.md) | `raidkon\unified\async` | [polyfill.md](polyfill.md) |
| [stream](../../../docs/stream/README.md) | `raidkon\unified\stream` | [polyfill.md](polyfill.md) |
| [exec](../../../docs/exec/README.md) | `raidkon\unified\exec` | [php-api-public.md](php-api-public.md) |
