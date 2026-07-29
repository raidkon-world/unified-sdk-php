#!/usr/bin/env bash
# Удаляет in-tree артефакты configure/make из корня пакета и src/.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

if [ -d autom4te.cache ] && [ ! -w autom4te.cache ]; then
	echo "autom4te.cache принадлежит root — сначала: sudo chown -R \"\$(whoami)\" autom4te.cache modules .libs src" >&2
	exit 1
fi

rm -rf autom4te.cache modules .libs
rm -f configure configure~ config.h config.h.in~ config.log config.nice config.status \
	libtool Makefile Makefile.fragments Makefile.objects \
	raidkon_unified.la raidkon_unified.so \
	*.lo *.dep conftest.*

SRC="$ROOT/src"
if [ -d "$SRC" ]; then
	cd "$SRC"
	for _dir in autom4te.cache modules build; do
		if [ -d "$_dir" ] && [ ! -w "$_dir" ]; then
			echo "$_dir принадлежит root — сначала: sudo chown -R \"\$(whoami)\" \"$SRC\"" >&2
			exit 1
		fi
	done
	while IFS= read -r -d '' _libs; do
		if [ ! -w "$_libs" ]; then
			echo "$_libs принадлежит root — сначала: sudo chown -R \"\$(whoami)\" \"$SRC\"" >&2
			exit 1
		fi
	done < <(find . -type d -name .libs -print0 2>/dev/null || true)

	rm -rf autom4te.cache modules build
	find . -type d -name .libs -prune -exec rm -rf {} + 2>/dev/null || true
	rm -f configure configure~ config.h config.h.in config.h.in~ config.log config.nice config.status \
		libtool Makefile Makefile.fragments Makefile.objects run-tests.php \
		configure.ac \
		*.lo *.dep conftest.*
	cd "$ROOT"
fi

echo "Cleaned in-tree build artifacts in $ROOT"
