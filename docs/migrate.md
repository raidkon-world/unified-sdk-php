# План выравнивания PHP SDK с global docs

Контракты: [`../../../docs/`](../../../docs/README.md). Эталон реализации для Go/Python/TypeScript — `reference/php-inc/` (не `sdk/php/tests/`).

Исходники: [`../reference/php-inc/`](../reference/php-inc/), [`../src/c/`](../src/c/). Статус legacy: [drop.md](drop.md).

**Обновлено:** 2026-07-08.

---

## Статус

**Всё приведено в соответствие с документацией** по socket-bridge и async (см. global docs).

| Раздел | PHP | Go | Python | TypeScript |
|--------|:---:|:--:|:------:|:----------:|
| [Socket bridge](../../../docs/socket-bridge/README.md) | ✅ | ✅ | ✅ | ✅ |
| [Async](../../../docs/async/README.md) | ✅ | ✅ | ✅ | ✅ |
| [Stream](../../../docs/stream/README.md) | ✅ | ✅ | ✅ | ✅ |
| [FS](../../../docs/fs/README.md) | ✅ | ✅ | ✅ | ✅ |
| [UFSR](../../../docs/ufsr/README.md) | ✅ | ✅ | ✅ | ✅ |
| [Exec](../../../docs/exec/README.md) | ✅ | ✅ | ✅ | ✅ |

| Символ | Значение |
|--------|----------|
| ✅ | Соответствует контракту |
| ⚠️ | Работает, но есть расхождения |

PHP — эталонная реализация по fs/ufsr/stream/exec/socket-bridge/async.

---

## Закрыто

| Зона | Статус |
|------|--------|
| **FS** | `Path`, `Entity`, `EntityInfo`, `Finder`, реестры, dispatch (`src/c/fs/`, `polyfill/fs/`) |
| **UFSR** | `UfsrFs`, wire 0.0.1, packer, `reference/php-inc/fs/provider/ufsr/`, C в `src/c/fs/ufsr/` |
| **Stream** | `StreamInterface`, `SocketStreamInterface`, proxy, C `stream_ops.c` |
| **Exec** | `Execute`, `ExecuteRegistry`, pipes, builtin overrides |
| **Socket bridge** | wire v2, `Client`, `Server.onEvent` + `Server.loop(ms?)`, C wire-слой, `CallPromiseInterface` |
| **Async** | `PromiseInterface`, `CallPromiseInterface`, `polyfill\async\Promise` / `CallPromise`, `async\{all,allSettled,any,race}`, `sleep()`, `timeout()` |

Cross-read UFSR: образы `php-crypt/tests/{suite}/stub-ufsr/app.ufsr` (используются Go/py/ts тестами).

---

## Тесты

```bash
cd sdk/php && ./scripts/build.sh   # при необходимости
# прогон по окружению расширения raidkon_unified
```

UFSR fixtures для кросс-SDK: `module-data-bridge/php-crypt/tests/glob/stub-ufsr/app.ufsr` (и др. suite).

---

## Вне контракта

- NS-dispatch (`raidkon\unified\ns`) — архив [php-unified-ns-concept](../../php-unified-ns-concept/README.md)
- Browser / WS gateway
