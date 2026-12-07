# raidkon-unified PHP extension

Приватный репозиторий PHP-расширения **raidkon-unified** (namespace `raidkon\unified`).

- **Версия:** см. [`VERSION`](VERSION)
- **PHP:** 8.4, ABI `no-debug-non-zts-20240924`
- **Структура:** [`STRUCTURE.md`](STRUCTURE.md)
- **Документация API:** [`docs/README.md`](docs/README.md)
- **Миграция в unified-php:** [`docs/migration.md`](docs/migration.md)

## Сборка

```bash
./scripts/build.sh
```

Артефакты:

- `.build/dist/raidkon_unified.so` — модуль для локальной установки
- `.build/dist/raidkon-unified-<VERSION>.so` — именованный release-артефакт (как в CI)

## Установка в PHP

```bash
sudo cp .build/dist/raidkon_unified.so "$(php-config --extension-dir)/"
echo 'extension=raidkon_unified' | sudo tee /etc/php/8.4/mods-available/raidkon_unified.ini
sudo phpenmod raidkon_unified
```

## Релизы

GitHub Actions (`.github/workflows/build-release.yml`) собирает `.so` при push в `main`, по тегу `v*` и вручную. Release-артефакт: `raidkon-unified-<VERSION>.so`.

## Потребители

В monorepo `module-data-bridge` подключается как git submodule:

```
ext/raidkon-unified/sdk/php → git@github.com:raidkon-world/unified-sdk-php.git
```
