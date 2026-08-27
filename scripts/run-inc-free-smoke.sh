#!/usr/bin/env bash
# Alias for default C-only bootstrap tests (.so without reference/php-inc in extension_dir).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
exec bash "$ROOT/scripts/run-bootstrap-tests.sh"
