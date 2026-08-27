#!/usr/bin/env bash
# Minimal phpt runner for bootstrap tests (avoids full run-tests.php harness).
set -euo pipefail

phpt="${1:?usage: run-phpt-file.sh test.phpt}"

if [[ ! -f "$phpt" ]]; then
	echo "not found: $phpt" >&2
	exit 1
fi

body="$(php -r '
	$c = file_get_contents($argv[1]);
	if (!preg_match("/--FILE--\r?\n(.*?)\r?\n--EXPECT--\r?\n(.*)\s*\z/s", $c, $m)) {
		fwrite(STDERR, "invalid phpt: {$argv[1]}\n");
		exit(2);
	}
	file_put_contents($argv[2], $m[1]);
	file_put_contents($argv[3], rtrim($m[2]) . "\n");
' "$phpt" /tmp/raidkon-phpt-body.php /tmp/raidkon-phpt-expect.txt)"

tmp_out="$(mktemp)"
php_args=()
if [[ -n "${TEST_PHP_ARGS:-}" ]]; then
	# shellcheck disable=SC2206
	php_args=(${TEST_PHP_ARGS})
fi
if ! php "${php_args[@]}" -d display_errors=stderr /tmp/raidkon-phpt-body.php >"$tmp_out" 2>/dev/null; then
	echo "FAIL $phpt (runtime error)" >&2
	cat "$tmp_out" >&2
	rm -f "$tmp_out" /tmp/raidkon-phpt-body.php /tmp/raidkon-phpt-expect.txt
	exit 1
fi

if ! diff -u /tmp/raidkon-phpt-expect.txt "$tmp_out"; then
	echo "FAIL $phpt" >&2
	rm -f "$tmp_out" /tmp/raidkon-phpt-body.php /tmp/raidkon-phpt-expect.txt
	exit 1
fi

rm -f "$tmp_out" /tmp/raidkon-phpt-body.php /tmp/raidkon-phpt-expect.txt
echo "PASS $phpt"
