# raidkon/unified-php-stubs — runtime bootstrap

Канонические файлы пакета: `bootstrap-php.php` и `composer.json` в **корне** репозитория [raidkon/unified-php](https://github.com/raidkon/unified-php).

Текущий релиз с этими файлами: **v1.0.11**.

## Проблема

`composer.json` регистрировал `stubs/` через PSR-4 в runtime. IDE-stub `Promise::deferred()` имеет пустое тело `{}` → `TypeError` в PHP 8.4, если runtime не инициализирован через C `.so` (или dev-fallback `reference/php-inc/` по `RAIDKON_UNIFIED_INC`).

## Решение

1. **Убрать PSR-4 autoload stubs** — stubs только для IDE (каталог в пакете), не для composer autoload.
2. **`bootstrap-php.php`** — единственная точка входа:
   - `raidkon_unified_runtime_ready()` — ext или dev-fallback из `reference/php-inc/` (`RAIDKON_UNIFIED_INC`);
   - fail-fast, если polyfill не найден;
   - не выходить рано только из-за `extension_loaded` / `await`.

## Workflow

1. Правки — в корне репозитория (`bootstrap-php.php`, `composer.json`).
2. Закоммитить, тег `vX.Y.Z`.
3. В потребителях (backend и др.) обновить зависимость:

```bash
composer update raidkon/unified-php-stubs
```

4. Сверить с vendor:

```bash
diff -u /path/to/unified-php/bootstrap-php.php vendor/raidkon/unified-php-stubs/bootstrap-php.php
diff -u /path/to/unified-php/composer.json vendor/raidkon/unified-php-stubs/composer.json
```

## Repro (backend)

Repro-скрипты остаются в backend (`tools/repro/`):

```bash
php tools/repro/promise-stub-deferred-repro.php
bash tools/repro/run-glob-suite.sh
```
