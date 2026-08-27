#!/usr/bin/env bash
# Parallel cold starts without flock — must not fatal on bootstrap (v1.0.12+).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORKERS="${1:-32}"
EXT_SO="${ROOT}/.build/dist/raidkon_unified.so"
PHP_ARGS=()

if [[ -f "$EXT_SO" ]]; then
	PHP_ARGS+=(-d "extension=${EXT_SO}")
fi

if ! php "${PHP_ARGS[@]}" -r 'exit(extension_loaded("raidkon_unified") ? 0 : 1);'; then
	echo "SKIP: ext-raidkon_unified not loaded" >&2
	exit 0
fi

pids=()
for ((w = 1; w <= WORKERS; w++)); do
	(
		php "${PHP_ARGS[@]}" -r '
			$e = "raidkon\\unified\\stream\\enums\\LockOperation";
			if (!enum_exists($e, false)) { fwrite(STDERR, "enum missing\n"); exit(1); }
			$f = (new ReflectionEnum($e))->getFileName();
			if (str_contains($f, "/tmp/raidkon_unified_boot")) { fwrite(STDERR, "tmp path: $f\n"); exit(1); }
		'
	) &
	pids+=($!)
done

failed=0
for pid in "${pids[@]}"; do
	if ! wait "$pid"; then
		failed=1
	fi
done

if [[ "$failed" -ne 0 ]]; then
	echo "parallel bootstrap stress: FAIL (${WORKERS} workers)" >&2
	exit 1
fi

echo "parallel bootstrap stress: OK (${WORKERS} workers)"
