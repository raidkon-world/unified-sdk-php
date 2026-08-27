#!/usr/bin/env bash
# Bootstrap regression tests (phpt + parallel stress).
# Default: C-only (.so without reference/php-inc in extension_dir).
# Legacy inc RINIT: RAIDKON_UNIFIED_INC_LEGACY=1 (or RAIDKON_UNIFIED_INC_FREE=0 for back-compat).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

bash "$ROOT/scripts/check-inc-php-open-tag.sh"

INC_LEGACY="${RAIDKON_UNIFIED_INC_LEGACY:-0}"
if [[ "${RAIDKON_UNIFIED_INC_FREE:-}" == "0" ]]; then
	INC_LEGACY=1
fi
if [[ "$INC_LEGACY" == "1" ]]; then
	export RAIDKON_UNIFIED_INC_LEGACY=1
fi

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

SO="${ROOT}/.build/dist/raidkon_unified.so"
if [[ -f "$SO" ]]; then
	cp -f "$SO" "${EXT_DIR}/raidkon_unified.so"
	has_ext=1
fi

if [[ "$has_ext" -eq 0 ]]; then
	echo "SKIP bootstrap tests: raidkon_unified.so not in extension_dir" >&2
	exit 0
fi

export TEST_PHP_ARGS="${TEST_PHP_ARGS:-} -d extension=${EXT_DIR}/raidkon_unified.so"

php -d "extension=${EXT_DIR}/raidkon_unified.so" -r '
if (!extension_loaded("raidkon_unified")) { fwrite(STDERR, "extension not loaded\n"); exit(1); }
echo raidkon\unified\version(), "\n";
if (!interface_exists("raidkon\\unified\\fs\\interfaces\\FsInterface", false)) { fwrite(STDERR, "FsInterface missing\n"); exit(1); }
if (!enum_exists("raidkon\\unified\\stream\\enums\\LockOperation", false)) { fwrite(STDERR, "LockOperation missing\n"); exit(1); }
if (!class_exists("raidkon\\unified\\polyfill\\async\\Promise", false)) { fwrite(STDERR, "Promise missing\n"); exit(1); }
'

if [[ "$INC_LEGACY" == "1" ]]; then
	echo "Installing reference/php-inc -> ${EXT_DIR} (legacy) ..."
	cp -a "$ROOT/reference/php-inc/." "$EXT_DIR/"
fi

if compgen -G "$ROOT/tests/bootstrap/"'*.phpt' > /dev/null; then
	for phpt in "$ROOT"/tests/bootstrap/*.phpt; do
		[[ -f "$phpt" ]] || continue
		bash "$ROOT/scripts/run-phpt-file.sh" "$phpt"
	done
else
	echo "no bootstrap phpt tests found" >&2
fi

bash "$ROOT/tests/bootstrap/run_parallel_stress.sh" 32

if [[ "$INC_LEGACY" == "1" ]]; then
	echo "bootstrap tests (legacy inc): OK"
else
	echo "bootstrap tests (C-only): OK"
fi
