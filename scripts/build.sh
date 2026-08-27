#!/usr/bin/env bash
# Out-of-tree сборка: артефакты в .build/out/, .so — в .build/dist/.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

VERSION="$(tr -d '[:space:]' < "$ROOT/VERSION")"
RELEASE_NAME="raidkon-unified-${VERSION}.so"

if [ ! -w autotools ]; then
	echo "Нет прав на autotools/ (часто после docker build от root)." >&2
	echo "Один раз: sudo chown -R \"\$(whoami)\" autotools autom4te.cache modules .libs" >&2
	exit 1
fi

bash "$ROOT/scripts/check-inc-php-open-tag.sh"

if [ -d autom4te.cache ] && [ ! -w autom4te.cache ]; then
	echo "autom4te.cache принадлежит root — сначала: sudo chown -R \"\$(whoami)\" autom4te.cache" >&2
	exit 1
fi

# phpize не перегенерирует configure при изменении config.m4 — сбрасываем устаревшие артефакты.
rm -f configure config.h config.status config.nice config.log libtool
rm -f Makefile Makefile.fragments Makefile.objects run-tests.php
rm -rf .build/out
phpize
mkdir -p .build/out .build/dist
(
	cd .build/out
	../../configure --enable-raidkon-unified "$@"
	make -j"$(nproc)"
)

_so=""
for _candidate in .build/out/modules/raidkon_unified.so .build/out/.libs/raidkon_unified.so; do
	if [ -f "$ROOT/$_candidate" ]; then
		_so="$_candidate"
		break
	fi
done

if [ -z "$_so" ]; then
	echo "raidkon_unified.so not found under .build/out" >&2
	exit 1
fi

cp -f "$ROOT/$_so" "$ROOT/.build/dist/raidkon_unified.so"
cp -f "$ROOT/$_so" "$ROOT/.build/dist/$RELEASE_NAME"
echo "Built: $ROOT/.build/dist/raidkon_unified.so"
echo "Release: $ROOT/.build/dist/$RELEASE_NAME"
