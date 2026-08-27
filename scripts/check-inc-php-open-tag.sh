#!/usr/bin/env bash
# Fail if any reference/php-inc/*.inc does not start with <?php (legacy RINIT compile guard).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
missing=0

while IFS= read -r -d '' file; do
	if ! head -c 5 "$file" | grep -q '<?php'; then
		echo "missing <?php open tag: ${file#$ROOT/}" >&2
		missing=1
	fi
done < <(find "$ROOT/reference/php-inc" -type f -name '*.inc' -print0)

if [[ "$missing" -ne 0 ]]; then
	exit 1
fi

echo "check-inc-php-open-tag: OK ($(find "$ROOT/reference/php-inc" -type f -name '*.inc' | wc -l) files)"
