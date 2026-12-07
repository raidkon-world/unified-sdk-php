# raidkon/unified-php-stubs

IDE-only заглушки для публичного API расширения **raidkon-unified** (`raidkon\unified\*`).

Runtime — C-расширение `.so` (`.so`-only; `reference/php-inc/` не загружается). Файлы в `stubs/` **не выполняются** в production; они нужны PHPStorm и Intelephense для автодополнения и навигации.

## Установка (backend / monorepo)

### Packagist (когда опубликован)

```json
{
    "require-dev": {
        "raidkon/unified-php-stubs": "^1.0"
    }
}
```

### VCS (приватный репозиторий unified-sdk-php)

```json
{
    "repositories": [
        {
            "type": "vcs",
            "url": "git@github.com:raidkon-world/unified-sdk-php.git"
        }
    ],
    "require-dev": {
        "raidkon/unified-php-stubs": "0.1.0"
    }
}
```

После `composer update` namespace `raidkon\unified\` резолвится через PSR-4 autoload пакета.

## Покрытие

| Namespace | Содержание |
|-----------|------------|
| `raidkon\unified\http` | `fetch()`, Request, Response, InitOptions |
| `raidkon\unified\async` | PromiseInterface, sleep, timeout |
| `raidkon\unified\polyfill\async` | Promise, EventLoop, `await()` |
| `raidkon\unified\fs` | Path, Finder, Entity, реестры, options |
| `raidkon\unified\exec` | Execute, parser, registry |
| `raidkon\unified\exceptions` | FS/exec исключения |

Внутренние provider-бэкенды (`fs/provider/ufsr`) не включены.

## Регенерация

```bash
php scripts/generate-stubs.php
```

Источник: `reference/php-inc/`. Версия пакета синхронизирована с [`VERSION`](../VERSION).
