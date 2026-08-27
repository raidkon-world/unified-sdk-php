# Reference-only PHP sources (`reference/php-inc/`)

Каталог **не используется в runtime** расширения `raidkon_unified`.

## Назначение

- Эталон реализации контрактов `raidkon\unified\*` для других SDK (Go, Python, TypeScript) — см. [`docs/migrate.md`](../docs/migrate.md).
- Источник для регенерации IDE-stubs: `php scripts/generate-stubs.php` → `stubs/`.
- Опциональный dev-fallback для `bootstrap-php.php` через `RAIDKON_UNIFIED_INC=<путь>/reference/php-inc` (без собранного `.so`).

## Runtime

Production и тесты работают **только** через C-расширение (`.so`). RINIT по умолчанию — C MINIT (без компиляции `.inc`); `reference/php-inc/` в `extension_dir` не копируется.

Legacy RINIT с компиляцией `.inc` из `extension_dir`: `RAIDKON_UNIFIED_INC_LEGACY=1` (отладка; в CI и bootstrap-тестах по умолчанию выключено).

## Структура

```
reference/php-inc/
├── async/         # raidkon\unified\async
├── exceptions/
├── exec/
├── fs/            # + provider/ufsr/
├── http/
├── polyfill/
└── stream/
```

Реализация в C: [`../src/c/`](../src/c/).
