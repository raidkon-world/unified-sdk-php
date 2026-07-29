# Zip / libzip на UfsrFs mount

Как читать `.xlsx`, `.ods` и другие zip-архивы, когда приложение смонтировано через **UfsrFs** (`/container/app`), а libzip обходит PHP stream layer.

**Связано:** [architecture.md](../../../docs/ufsr/architecture.md) (политика RAM).

**Статус документа:** план реализации (не внедрено).

---

## Симптомы

### php-spreadsheet P10 (stub-ufsr)

Фазы 1–9 проходят; падает **фаза 10** (PHPUnit на UfsrFs mount).

Типичный итог:

```text
Tests: 20669, Errors: 622, Failures: 16, …
Итого [stub-ufsr]: OK=0 FAIL=1
```

Разбивка ошибок (прогон 2026-06-30):

| Класс | ~кол-во | Пример |
| ----- | ------- | ------ |
| `Could not find zip member` | **519** | `zip:///container/app/.../NamedRanges.xlsx#_rels\.rels` |
| `Unable to identify a reader` | **17** | `IOFactory::load` не распознал xlsx |
| `File tests/data/... not found` | **~30** | `blue_square.png` — **не zip**, см. § Остаточные ошибки |
| SampleTest risky | 44 | output buffers — побочный эффект |

**Что уже работает после ISSUE-020:** data provider’ы с `require 'tests/data/…'` (`BinaryComparisonTest` — OK на stub-ufsr). Проблема P10 — **не include-path**.

### Probe

`php-crypt/tools/zetep-ufsr-root-cause-probe.php php-spreadsheet zip`:

- `file_get_contents($ufsrPath)` — OK, magic `PK` читается;
- `ZipArchive::open($ufsrPath)` — `9` (`ER_NOENT`);
- `copy($ufsrPath, '/tmp/…')` + `ZipArchive::open('/tmp/…')` — OK.

---

## Почему mount не помогает libzip

### Где мы перехватываем сегодня

`raidkon_unified` работает на **уровне PHP/Zend**, не на syscall:

| Слой | Примеры | Файлы |
| ---- | ------- | ----- |
| Internal PHP functions | `fopen`, `file_get_contents`, `is_file`, … | `override.c` |
| `file://` stream wrapper | `url_stat`, `stream_opener` | `stream_hook.c` |
| Include / require | `zend_stream_open`, `stream_resolve_include_path` | `override.c` |

Для путей на custom FS в `file://` есть **temp spill** (`raidkon_unified_file_stream_open_temp_spill`): содержимое читается через virtual FS (`file_get_contents`), пишется в `/tmp/raidkon-ufsr-XXXXXX`, stream отдаётся по **реальному** пути на диске.

### Что делает libzip

```text
ZipArchive::open($path)
  → ext-zip (C)
  → zip_open(path) / zip_source_file(path)
  → open(2) по строке пути в ФС хоста
```

```text
fopen('zip:///path/archive.xlsx#member')
  → zip stream wrapper (ext-zip)
  → открывает архив через libzip по пути к .xlsx
  → снова open(2), не наш file-wrapper
```

**Нативный `open(2)` мы не перехватываем.** Файл `/container/app/…/file.xlsx` существует в **UfsrFs**, не на диске контейнера → libzip получает `ENOENT`.

`temp_spill` в `stream_hook.c` срабатывает только для **`file://`**. Потоки **`zip://`** и **`ZipArchive`** в libzip идут **мимо** этого hook’а.

### Относительные пути в `zip://`

В логе встречаются оба варианта:

```text
zip:///container/app/tests/.../NamedRanges.xlsx#_rels\.rels   ← абсолютный
zip://tests/data/Reader/XLSX/blankcell.xlsx#_rels\.rels     ← относительный
```

Даже при materialize в `/tmp` относительный архив без resolve на mount останется неверным. Resolve обязателен **до** передачи пути в libzip.

---

## Рассмотренные варианты

| Вариант | Суть | Плюсы | Минусы |
| ------- | ---- | ----- | ------ |
| **A. Materialize → `/tmp`** | hook ZipArchive + zip wrapper; перед libzip `copy`/`spill` на диск | Просто (как `temp_spill`), предсказуемо | Полная копия архива; диск; не «прямо» из ufsr |
| **B. `zip_source_function` → UfsrFs** | hook те же точки; `zip_open_from_source` + callbacks read/seek по UfsrFs | Без temp-файла; данные по запросу из образа | Сложнее; много seek; нагрузка на UfsrFs |
| **C. FUSE / shadow path** | `/container/app` как реальная ФС для ядра | Любой нативный код, не только PHP | Docker, mount-права, синхронизация write |
| **D. LD_PRELOAD `zip_open`** | interposition libzip в процессе | Ловит всё в процессе | Хрупко, глобально, версии libzip |

**Выбранный план: B** — чтение архива через **`zip_source_function`**, данные из UfsrFs по offset, без обязательного spill на диск.

Вариант A остаётся **fallback** (если source API недоступен или для отладки). FUSE (C) — out of scope для php-crypt P10.

---

## Планируемое решение

### Идея

В `raidkon_unified` при `MINIT` (если загружен `ext-zip` + libzip):

1. Сохранить оригинальные handler’ы **`ZipArchive::open`** (и при необходимости связанные методы).
2. Сохранить оригинальный **`stream_opener`** у `php_stream_zip_wrapper`.
3. В своих обёртках:
   - **resolve** пути архива (`mount_path_effective_present`, cwd, mount prefix);
   - если путь на **custom FS** (UfsrFs) — открыть через **`zip_open_from_source`**, иначе делегировать оригиналу.

### `zip_source` и UfsrFs

```text
ZipArchive::open('/container/app/data.xlsx')
       │
       ▼
raidkon_zip_open_from_ufsr(present_path)
       │
       ├─ stat/size через virtual FS (filesize)
       ├─ zip_source_function(callbacks)
       │     read(offset, buf, len)  → UfsrFs read / ContentStream
       │     (libzip random access по архиву)
       └─ zip_open_from_source(source)
       │
       ▼
libzip парсит central directory, читает члены — без open(2) на ufsr-путь
```

**Контекст source** (на архив):

- `present_path` — канонический путь на mount;
- ленивый handle/stream UfsrFs (открыть при первом read);
- опционально: буфер только под **запрошенный** фрагмент (см. политику RAM в [architecture.md](../../../docs/ufsr/architecture.md) — не держать весь файл, если можно; на практике libzip много мелких read/seek).

**Важно:** это не zero-copy mmap ufsr → libzip. libzip всё равно запрашивает байты через callbacks; мы читаем из образа `.ufsr` так же, как `file_get_contents`, но **без записи всего архива в `/tmp`**.

### zip stream wrapper (`zip://`)

```text
fopen('zip:///container/app/foo.xlsx#_rels/.rels')
       │
       ▼
raidkon_zip_stream_opener(url)
       │
       ├─ parse: archive_path + '#' + member
       ├─ resolve archive_path (относительный → /container/app/…)
       ├─ если archive на custom FS:
       │     открыть архив через raidkon_zip_open_from_ufsr (общий кэш по path)
       │     передать в оригинальный zip opener уже «внутренний» handle / source
       └─ иначе → orig opener
```

Нужен **кэш открытых архивов** (path → `zip_t *` + refcount): один xlsx — десятки обращений `zip://…#member` в одном тесте.

### Общие компоненты (новые файлы)

Планируемая структура в `raidkon-unified/sdk/php`:

| Модуль | Назначение |
| ------ | ---------- |
| `src/c/fs/zip_hook.c` | MINIT/MSHUTDOWN, регистрация hook’ов |
| `src/c/fs/zip_source_ufsr.c` | `zip_source_function`, read/seek из UfsrFs |
| `src/c/fs/zip_hook.h` | API, кэш архивов |

Зависимости сборки: `libzip` (headers + link), проверка в `config.m4` (`--with-libzip` или через `php-config` от ext-zip).

Переиспользование:

- `raidkon_unified_mount_path_effective_present()` — resolve;
- `raidkon_fs_handler_path_has_registered` / `raidkon_fs_invoke_present` — определение custom FS;
- паттерн сохранения orig handler — как в `override.c`, `stream_hook.c`.

### Lifecycle temp / кэша

| Объект | Когда освобождать |
| ------ | ----------------- |
| `zip_source` + контекст | `zip_close` / destructor source |
| Кэш `zip_t` по path | refcount: `ZipArchive::close`, конец запроса (RSHUTDOWN), LRU при давлении |
| Буферы read | только на время одного callback (эфемерно) |

Запись (`ZipArchive::addFile`, modify) — **вне первой итерации**; P10 php-spreadsheet — только чтение.

---

## Что покроет решение

| Сценарий | Покрытие |
| -------- | -------- |
| `ZipArchive::open` на mount path | ✓ |
| `fopen` / `file_get_contents` через `zip://…#member` | ✓ |
| `.xlsx`, `.ods` (zip-based) | ✓ |
| Абсолютные `zip:///container/app/…` | ✓ (после resolve) |
| Относительные `zip://tests/data/…` | ✓ (resolve → `/container/app/tests/data/…`) |

**Не покроет** (отдельные задачи):

- обычные файлы без zip: `File tests/data/Writer/XLSX/blue_square.png not found` — resolve относительных путей в runtime PhpSpreadsheet (не libzip);
- `exec('unzip …')`, FFI, прямой libzip из других `.so`;
- SampleTest risky (output buffers).

Ожидаемый эффект на P10: устранение **~536** zip-related errors (519 + 17); останутся единицы по plain paths + косметика.

---

## Риски и ограничения

1. **Производительность** — libzip делает много `seek`/`read` по архиву; каждый вызов — UfsrFs `resolve` + read. Возможна деградация vs native disk; приемлемо для тестов, профилировать на больших xlsx.
2. **ContentStream** — при seek read-only потока возможна загрузка в `backingCache` (см. `ContentStream.inc`); для zip_source может понадобиться оптимизация «read range без полного кэша».
3. **Версии libzip** — ориентир PHP 8.4 в docker: `zip_open_from_source`, `zip_source_function`; при сборке проверять deprecated `zip_open`.
4. **Порядок загрузки** — `raidkon_unified` должен hook’нуть ext-zip после его MINIT (зависимость модуля или отложенный hook в `RINIT` первого запроса — уточнить при реализации).
5. **Re-entrancy** — callbacks не должны вызывать `ZipArchive::open` на тот же путь без guard.

---

## Регрессия (после реализации)

1. `zetep-ufsr-root-cause-probe.php php-spreadsheet zip` — `ZipArchive::open(direct)` OK на ufsr path.
2. php-spreadsheet stub-ufsr:
   - `DefinedNamesCalculationTest` — без `Could not find zip member`;
   - `BinaryComparisonTest` — по-прежнему OK (ISSUE-020).
3. carbon stub-ufsr — нет регрессии (мало zip).
4. Память: нет утечек `zip_t`/source между прогонами PHPUnit.

---

## Этапы внедрения

1. **config.m4** — `RAIDKON_HAVE_LIBZIP`, link libzip.
2. **`zip_source_ufsr.c`** — минимальный source: `file_get_contents` в буфер для прототипа **или** сразу ranged read из UfsrFs (целевой вариант).
3. **Hook `ZipArchive::open`** — только custom paths.
4. **Hook zip stream wrapper** — parse URL, resolve, кэш архивов.
5. **Тесты** — probe + 2–3 PHPUnit filter на php-spreadsheet ufsr.
6. **Документация** — отметить «исправлено (zip_source)» в issue tracker.
7. Опционально: fallback materialize в `/tmp` по ini `raidkon.unified.zip_materialize=1`.

---

## Ссылки

- Лог P10: `php-crypt/runtime/pipeline-logs/.latest/php-spreadsheet.log`
