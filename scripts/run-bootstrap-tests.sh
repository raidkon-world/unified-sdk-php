#!/usr/bin/env bash
# Bootstrap regression tests (phpt + parallel stress). Requires built ext + src/inc in extension_dir.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

bash "$ROOT/scripts/check-inc-php-open-tag.sh"

EXT_DIR="$(php-config --extension-dir 2>/dev/null || true)"
if [[ -z "$EXT_DIR" ]]; then
	echo "SKIP bootstrap tests: php-config not found" >&2
	exit 0
fi

has_ext=0
if [[ -f "$EXT_DIR/raidkon_unified.so" ]]; then
	has_ext=1
elif php -m 2>/dev/null | grep -q raidkon_unified; then
	has_ext=1
fi
if [[ "$has_ext" -eq 0 ]]; then
	echo "SKIP bootstrap tests: raidkon_unified.so not in extension_dir (build + install inc first)" >&2
	exit 0
fi

echo "Installing src/inc -> ${EXT_DIR} ..."
cp -a "$ROOT/src/inc/." "$EXT_DIR/"

if [[ -f "$ROOT/.build/dist/raidkon_unified.so" ]]; then
	if ! php -m 2>/dev/null | grep -q raidkon_unified; then
		export TEST_PHP_ARGS="${TEST_PHP_ARGS:-} -d extension=$EXT_DIR/raidkon_unified.so"
	fi
fi

if compgen -G "$ROOT/tests/bootstrap/"'*.phpt' > /dev/null; then
	for phpt in "$ROOT"/tests/bootstrap/*.phpt; do
		bash "$ROOT/scripts/run-phpt-file.sh" "$phpt"
	done
else
	echo "no bootstrap phpt tests found" >&2
fi

bash "$ROOT/tests/bootstrap/run_parallel_stress.sh" 32

echo "bootstrap tests: OK"
