# autotools

Вспомогательные файлы для `phpize` / `configure` (`AC_CONFIG_AUX_DIR`).

Раньше лежали в `build/` (могут остаться root-owned после docker in-tree сборки).
Используйте `./scripts/build.sh` — артефакты в `.build/out/`, `.so` в `.build/dist/`.

Если `phpize` падает с Permission denied:

```bash
sudo chown -R "$(whoami)" autotools autom4te.cache modules .libs
./scripts/clean-root.sh
```
