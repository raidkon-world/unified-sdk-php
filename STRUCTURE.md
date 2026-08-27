# Структура репозитория unified-php

Корень репозитория — self-contained дерево PHP-расширения (phpize/configure/make).

```
unified-php/
├── VERSION                      # Семантическая версия (1.0.0)
├── README.md                    # Быстрый старт
├── STRUCTURE.md                 # Этот файл
├── .github/workflows/
│   └── build-release.yml        # CI: сборка .so + GitHub Release
├── configure.ac                 # Autoconf (phpize-совместимый)
├── config.m4                    # Точка входа → src/config.m4
├── config.h.in                  # Заголовок конфигурации
├── run-tests.php                # PHP test runner (upstream)
├── build/                       # Autotools/php.m4 (AC_CONFIG_AUX_DIR)
├── autotools/                   # Зеркало build/ для docker/root-owned recovery
├── scripts/
│   ├── build.sh                 # Out-of-tree сборка → .build/dist/
│   └── clean-root.sh            # Очистка in-tree артефактов
├── src/
│   ├── config.m4                # PHP_ARG_ENABLE(raidkon_unified, …)
│   ├── c/                       # Zend extension (C)
│   │   ├── extension.c          # Модуль, raidkon_unified_version()
│   │   ├── bootstrap.c          # SPL / polyfill bootstrap
│   │   ├── fs/                  # Filesystem dispatch
│   │   ├── exec/                # Process execution
│   │   ├── stream/              # Stream overrides
│   │   ├── async/               # Promise / Fiber
│   │   ├── http/                # HTTP fetch (experimental)
│   │   └── service_bridge/      # Socket bridge wire protocol
│   └── public/c/                # C hooks для sibling-расширений
├── reference/
│   └── php-inc/                 # Reference-only PHP (не runtime; cross-SDK + stubs)
├── stubs/                       # IDE stubs (из reference/php-inc)
├── tests/
│   ├── socket_bridge/           # phpt интеграционные тесты
│   ├── ufsr/                    # PHPUnit UFSR provider
│   ├── fs/                      # Glob/regex unit tests
│   └── async/                   # Polyfill concurrent tests
├── docs/                        # API, migrate, polyfill, drop
└── tools/                       # Smoke / pcov утилиты
```

## Сборка

| Команда | Результат |
|---------|-----------|
| `./scripts/build.sh` | `.build/out/` (make tree), `.build/dist/raidkon_unified.so` |
| `phpize && ./configure --enable-raidkon-unified && make` | In-tree `modules/raidkon_unified.so` |

Рекомендуется **out-of-tree** через `scripts/build.sh` — артефакты не засоряют корень.

## Версионирование

| Файл | Назначение |
|------|------------|
| `VERSION` | Источник истины для CI и release-имени |
| `src/c/extension.h` | `PHP_RAIDKON_UNIFIED_VERSION` — runtime `raidkon\unified\version()` |

При релизе обновляйте оба файла и создавайте тег `v<VERSION>`.

## Submodule в module-data-bridge

```
module-data-bridge/
└── ext/raidkon-unified/sdk/php/   ← этот репозиторий (submodule)
```

Потребители (Docker, embed):

- `go-embed-php-demo/scripts/build-php-extensions.sh`
- `go-embed-php-demo/Dockerfile`
