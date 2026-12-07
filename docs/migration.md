# Миграция PHP SDK в отдельный репозиторий (unified-php 1.0.0)

**Обновлено:** 2026-07-29.

Документ описывает инфраструктурную миграцию: вынос PHP-расширения из monorepo `module-data-bridge` в приватный репозиторий [`raidkon/unified-php`](https://github.com/raidkon/unified-php), первый релиз **1.0.0** и сопутствующие изменения.

> **Не путать с** [migrate.md](migrate.md) — там план выравнивания PHP API с глобальными контрактами `raidkon-unified/docs`, а не история разделения репозиториев.

---

## Что сделано

| Этап | Результат |
|------|-----------|
| Вынос исходников | Код из `module-data-bridge/ext/raidkon-unified/sdk/php` перенесён в `git@github.com:raidkon-world/unified-sdk-php.git` |
| Submodule | В monorepo тот же путь подключён как git submodule |
| Первый релиз | `VERSION` = `1.0.0`, тег `v1.0.0`, артефакты `raidkon-unified-1.0.0.so` (glibc/bookworm) и `raidkon-unified.alpine.1.0.0.so` (musl/Alpine) |
| CI | GitHub Actions собирает `.so` для PHP 8.4 и публикует Release по тегу `v*` |
| HTTP fetch | Namespace `raidkon\unified\http\` — асинхронный `fetch()` поверх EventLoop / curl_multi |
| Очистка | Каталог `php-old` (временная копия до проверки submodule) удалён после верификации |

---

## Разделение репозитория

**Было:** PHP SDK жил внутри monorepo `module-data-bridge` как обычная директория.

**Стало:** самостоятельный приватный репозиторий **unified-php**, подключённый submodule'ом без смены пути в дереве monorepo:

```
module-data-bridge/
└── ext/raidkon-unified/sdk/php/   ← submodule → raidkon/unified-php
```

Запись в `.gitmodules` monorepo:

```ini
[submodule "ext/raidkon-unified/sdk/php"]
    path = ext/raidkon-unified/sdk/php
    url = git@github.com:raidkon-world/unified-sdk-php.git
```

### Клонирование и обновление submodule

```bash
# при первом клоне monorepo
git submodule update --init ext/raidkon-unified/sdk/php

# обновить до коммита, зафиксированного в monorepo
git submodule update ext/raidkon-unified/sdk/php

# перейти на конкретный тег релиза внутри submodule
cd ext/raidkon-unified/sdk/php
git fetch --tags
git checkout v1.0.0
```

Остальные SDK (`go`, `py`, `ts`) остаются в monorepo под `ext/raidkon-unified/sdk/`.

### Каталог `php-old`

На переходный период исходники дублировались в `php-old` для сравнения и отката. После проверки submodule, CI и релиза `v1.0.0` каталог переименовали и удалили — единственный источник истины теперь репозиторий **unified-php**.

---

## Версионирование

| Место | Значение | Назначение |
|-------|----------|------------|
| [`VERSION`](../VERSION) | `1.0.0` | Источник истины для CI и имени release-артефакта |
| [`src/c/extension.h`](../src/c/extension.h) | `PHP_RAIDKON_UNIFIED_VERSION` | Runtime: `raidkon\unified\version()` |
| Git-тег | `v1.0.0` | Триггер GitHub Release |
| Release-файл (Debian/glibc) | `raidkon-unified-1.0.0.so` | Именованный бинарник для bookworm и совместимых glibc-образов (ABI `no-debug-non-zts-20240924`, PHP 8.4) |
| Release-файл (Alpine/musl) | `raidkon-unified.alpine.1.0.0.so` | То же для Alpine/musl (имя с суффиксом `.alpine.`) |

Помимо release-имени `./scripts/build.sh` кладёт копию `raidkon_unified.so` в `.build/dist/` — удобно для локальной установки.

### Workflow bump версии

1. Обновить [`VERSION`](../VERSION) (например `1.0.1`).
2. Синхронизировать `PHP_RAIDKON_UNIFIED_VERSION` в [`src/c/extension.h`](../src/c/extension.h).
3. Закоммитить в **unified-php**, push в `main`.
4. Создать и запушить тег `v<VERSION>`:

```bash
git tag -a v1.0.1 -m "Release 1.0.1"
git push origin main --tags
```

5. Дождаться CI → скачать `raidkon-unified-1.0.1.so` и/или `raidkon-unified.alpine.1.0.1.so` из GitHub Release (в зависимости от целевого образа).
6. В monorepo `module-data-bridge` обновить указатель submodule на новый коммит/тег и закоммитить bump.

### 1.0.2

- **Fix:** `proc_open([], …)` — пустой `$descriptorSpec` снова наследует stdio (как в PHP), вместо перехвата unified-слоем с лишним stdout pipe. Затронуты Composer XdebugHandler и аналогичные вызовы.

### 1.0.5

- **Breaking:** удалён shim `raidkon\unified\async\await` и связанные `all` / `allSettled` / `any` / `race` из `async/functions.inc`. Канонический API — `raidkon\unified\polyfill\async\await` и статические методы `Promise::all()` / `allSettled()` / `any()` / `race()`.

### 1.0.6

- **Fix:** `exec("cmd > /dev/null")` — shell-редиректы и метасимволы идут через нативный `/bin/sh -c` (`CommandParser::requiresNativeShell`).

### 1.0.7

- **Fix:** `bootstrap-php.php` не подключает inc из `extension_dir`, если загружен `ext-raidkon_unified` (иначе «Cannot redeclare class» после RINIT). *(тогда `src/inc`, ныне `reference/php-inc/` — reference only)*

### 1.0.8

- **Fix:** `LockOperation` и другие stream enums — guard в `stream/bootstrap.inc` (`enum_exists`), ранний выход C-bootstrap при уже загруженном `LockOperation`, PID в `/tmp/raidkon_unified_boot_*` (параллельные процессы), не повторять bootstrap после частичной загрузки.

### 1.0.9

- **Fix:** `StreamType` и остальные `polyfill\stream` symbols — idempotent guards в каждом `polyfill/stream/*.inc` (тогда в `src/inc/`, ныне `reference/php-inc/`; прямой `require` из `extension_dir` после RINIT), skip в `src/c/stream/bootstrap.c` по symbol table, ранний выход C-bootstrap при `StreamType`, проверка `StreamType` в `bootstrap-php.php`.

### 1.0.10

- **Fix:** `polyfill/stream/bootstrap.inc` — `function_exists` guard для `registerStreamWrapper()` (Sentry #703 double-load через comprehensive bootstrap repro).

### 1.0.11

- **Fix:** `bootstrap-php.php` — fail-fast при активном IDE-stub Promise; polyfill до autoload stubs (Sentry #728 `Promise::deferred()` TypeError).
- **Fix:** `composer.json` — убран PSR-4 autoload `stubs/`; stubs только для IDE, runtime через `bootstrap-php.php`. Документация: [`stubs-bootstrap.md`](stubs-bootstrap.md).

---

## CI (GitHub Actions)

Workflow: [`.github/workflows/build-release.yml`](../.github/workflows/build-release.yml).

| Триггер | Действие |
|---------|----------|
| Push в `main` / `master` | Сборка, upload artifact |
| Push тега `v*` | Сборка + **GitHub Release** с `.so` |
| `workflow_dispatch` | Ручной запуск |

Сборка выполняется в двух контейнерах:

| Образ | Зависимости | Артефакт |
|-------|-------------|----------|
| `php:8.4-cli-bookworm` | `apt-get install autoconf build-essential` | `raidkon-unified-<VERSION>.so` |
| `php:8.4-cli-alpine` | `apk add $PHPIZE_DEPS bash` (не `php84-dev` — PHP в образе собран в `/usr/local`) | `raidkon-unified.alpine.<VERSION>.so` |

В обоих случаях: `./scripts/build.sh`, затем копирование `.build/dist/raidkon_unified.so` в release-имя. По тегу `v*` в Release прикрепляются **только** оба `.so` (без `*-php-inc.tar.gz`).

На Debian-шаге после сборки: `./scripts/run-bootstrap-tests.sh` (C-only RINIT по умолчанию) и `php tests/ufsr/run-tests.php` (UFSR suite, 619/619).

Проверка после сборки:

```bash
php -d "extension=$(pwd)/raidkon-unified-1.0.0.so" -r "echo raidkon\\unified\\version();"
# ожидается: 1.0.0
```

---

## Локальная сборка

```bash
cd ext/raidkon-unified/sdk/php   # или корень клона unified-php
./scripts/build.sh
```

Результат:

| Путь | Описание |
|------|----------|
| `.build/dist/raidkon_unified.so` | Модуль для `extension_dir` |
| `.build/dist/raidkon-unified-1.0.0.so` | Release-имя (как в CI) |

Установка (пример для PHP 8.4):

```bash
sudo cp .build/dist/raidkon_unified.so "$(php-config --extension-dir)/"
echo 'extension=raidkon_unified' | sudo tee /etc/php/8.4/mods-available/raidkon_unified.ini
sudo phpenmod raidkon_unified
```

При ошибках прав на `autotools/` после docker-сборки от root — см. подсказки в [`scripts/build.sh`](../scripts/build.sh).

---

## HTTP fetch API

Добавлен userland-слой `raidkon\unified\http\` (v1, polyfill-транспорт):

| Тип / функция | Файл | Роль |
|---------------|------|------|
| `fetch()` | [`reference/php-inc/http/fetch.inc`](../reference/php-inc/http/fetch.inc) | Точка входа (reference); runtime — C |
| `Request` | [`reference/php-inc/http/Request.php`](../reference/php-inc/http/Request.php) | URL + опции |
| `InitOptions` | [`reference/php-inc/http/InitOptions.php`](../reference/php-inc/http/InitOptions.php) | method, headers, body, signal |
| `Response` | [`reference/php-inc/http/Response.php`](../reference/php-inc/http/Response.php) | status, headers, body, `json()` |
| `AbortSignal` | [`reference/php-inc/http/AbortSignal.php`](../reference/php-inc/http/AbortSignal.php) | Минимальная отмена запроса |
| `Transport` | [`reference/php-inc/polyfill/http/Transport.inc`](../reference/php-inc/polyfill/http/Transport.inc) | curl_multi / stream_select (reference) |

Пример:

```php
use raidkon\unified\http\fetch;
use raidkon\unified\polyfill\async\await;

$response = await(fetch('https://example.com'));
echo $response->status(), "\n";
```

Конкурентные запросы — через `Promise::all()` / `allSettled()` из `raidkon\unified\polyfill\async`. Референсный тест: [`tests/async/http_fetch_concurrent.php`](../tests/async/http_fetch_concurrent.php).

C-bootstrap: [`src/c/http/bootstrap.c`](../src/c/http/bootstrap.c) (регистрация классов в C MINIT).

---

## Интеграция в backend (план)

Образ **`zetep-php-crypt`** и embed-сборки (`go-embed-php-demo`) сегодня компилируют расширение из submodule-пути:

```
ext/raidkon-unified/sdk/php → ./scripts/build.sh (или phpize/configure/make)
```

**Целевая схема** (на выбор при сборке Docker):

1. **Release-артефакт** — скачать `raidkon-unified-<VERSION>.so` (glibc) или `raidkon-unified.alpine.<VERSION>.so` (Alpine) с GitHub Release и положить в `extension_dir` образа (быстрее, воспроизводимо по версии).
2. **Сборка из submodule** — как сейчас в [`go-embed-php-demo/scripts/build-php-extensions.sh`](../../../go-embed-php-demo/scripts/build-php-extensions.sh): `build_unified()` → только `.so` в `extension_dir`.

В обоих случаях runtime — **только** C-расширение; `reference/php-inc/` не разворачивается в `extension_dir` (см. [reference/README.md](../reference/README.md)).

---

## IDE (PHPStorm / Intelephense)

### Composer (рекомендуется для backend)

Пакет **`raidkon/unified-php-stubs`** — только IDE-заглушки, без runtime `.so`. Autoload PSR-4: `raidkon\unified\` → `stubs/`.

**Packagist** (когда опубликован):

```json
{
    "require-dev": {
        "raidkon/unified-php-stubs": "^1.0"
    }
}
```

**VCS** (приватный репозиторий):

```json
{
    "repositories": [
        {
            "type": "vcs",
            "url": "git@github.com:raidkon-world/unified-sdk-php.git"
        }
    ],
    "require-dev": {
        "raidkon/unified-php-stubs": "1.0.0"
    }
}
```

После `composer update` PHPStorm и Intelephense резолвят `raidkon\unified\*` через `vendor/raidkon/unified-php-stubs/stubs/`. Подробности: [`stubs/README.md`](../stubs/README.md).

Регенерация заглушек из `reference/php-inc/`:

```bash
php scripts/generate-stubs.php
```

### Include path (альтернатива)

Без Composer — include path на эталон (reference only, не runtime):

```
<корень unified-php>/reference/php-inc/
```

В PHPStorm: *Settings → PHP → Include Path* → добавить `reference/php-inc` (или `stubs/`). Namespace `raidkon\unified\*` соответствует структуре подкаталогов.

Для monorepo: `module-data-bridge/ext/raidkon-unified/sdk/php/reference/php-inc/`.

---

## Связанные документы

| Документ | Содержание |
|----------|------------|
| [README.md](../README.md) | Быстрый старт репозитория unified-php |
| [STRUCTURE.md](../STRUCTURE.md) | Дерево каталогов, сборка, submodule |
| [migrate.md](migrate.md) | Выравнивание PHP API с global docs (не про git-миграцию) |
| [inc-README.md](inc-README.md) | Карта `reference/php-inc/`, C bootstrap |
