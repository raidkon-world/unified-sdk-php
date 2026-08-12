#!/usr/bin/env bash
# Repro: параллельные PHP-воркеры (Codeception --workers=N) заметно медленнее с ext-raidkon_unified.
#
# Не чинит ничего — только замеряет wall-clock при extension ON vs OFF.
#
# Два эффекта:
#   1) Cold start PHP с raidkon_unified ~в 2× дольше (RINIT: ~100+ compile_module → /tmp/raidkon_unified_boot_*).
#   2) Потребители (zetep backend tools/test/codecept.sh) держат flock на весь lifetime воркера
#      (CODECEPT_FLOCK_RUNTIME=1) из‑за гонок bootstrap — N воркеров фактически идут почти подряд.
#
# Запуск (из корня unified-php, нужен собранный ext + src/inc в extension_dir):
#   bash tools/repro/run-test-workers-slow-repro.sh
#   bash tools/repro/run-test-workers-slow-repro.sh 8 20
#
# В zetep backend (Docker):
#   docker compose exec php bash tools/repro/run-test-workers-slow-repro.sh 8 15
#
# Аргументы:
#   $1 — число воркеров (как --workers=N), по умолчанию 8
#   $2 — сколько холодных стартов PHP на воркер, по умолчанию 15
#
# Ожидание при баге / текущем поведении:
#   ON  ≫ OFF по времени (cold start и flock-each).
#   flock на весь lifetime воркера ≈ sum(work), без flock ≈ max(work).
set -euo pipefail

WORKERS="${1:-8}"
ITERS="${2:-15}"
WORK_MS="${WORK_MS:-400}"

if ! [[ "$WORKERS" =~ ^[0-9]+$ ]] || [[ "$WORKERS" -lt 1 ]]; then
	echo "Usage: $0 [workers] [iters_per_worker]" >&2
	exit 2
fi
if ! [[ "$ITERS" =~ ^[0-9]+$ ]] || [[ "$ITERS" -lt 1 ]]; then
	echo "Usage: $0 [workers] [iters_per_worker]" >&2
	exit 2
fi

if ! command -v php >/dev/null 2>&1; then
	echo "ОШИБКА: php не найден (запускайте внутри контейнера php)." >&2
	exit 2
fi

if ! php -r 'exit(extension_loaded("raidkon_unified") ? 0 : 1);'; then
	echo "ОШИБКА: требуется ext-raidkon_unified (см. scripts/build.sh или install-скрипт потребителя)." >&2
	exit 2
fi

TMP="$(mktemp -d)"
trap 'rm -rf -- "$TMP"' EXIT

# Тот же набор conf.d, но без raidkon_unified.ini — fair compare остальных расширений.
SCAN_OFF="$TMP/scan_off"
mkdir -p "$SCAN_OFF"
cp /usr/local/etc/php/conf.d/*.ini "$SCAN_OFF/" 2>/dev/null || true
rm -f "$SCAN_OFF/raidkon_unified.ini"

LOCK="$TMP/codecept-runtime.lock"
touch "$LOCK"

now_ms() {
	php -r 'echo (int) (microtime(true) * 1000);'
}

php_on() {
	php "$@"
}

php_off() {
	env PHP_INI_SCAN_DIR="$SCAN_OFF" php "$@"
}

echo "=== run-test workers slow repro (ext-raidkon_unified) ==="
echo "workers=$WORKERS iters_per_worker=$ITERS total_php_procs=$((WORKERS * ITERS))"
echo "ON  loaded: $(php_on -r 'echo extension_loaded("raidkon_unified") ? "yes" : "no";')"
echo "OFF loaded: $(php_off -r 'echo extension_loaded("raidkon_unified") ? "yes" : "no";')"
if php_on -r 'echo function_exists("raidkon\\unified\\version") ? raidkon\unified\version() : "";' 2>/dev/null | grep -q .; then
	echo "version:   $(php_on -r 'echo raidkon\unified\version();')"
fi
echo

# Параллельные воркеры, каждый делает ITERS холодных стартов PHP
# (имитация многих процессов вокруг шардов / codecept).
run_cold_starts() {
	local label="$1"
	local mode="$2"       # on|off
	local use_flock="$3"  # 0|1
	local start end w i
	local pids=()

	start="$(now_ms)"
	for ((w = 1; w <= WORKERS; w++)); do
		(
			for ((i = 1; i <= ITERS; i++)); do
				if [[ "$use_flock" == "1" ]]; then
					if [[ "$mode" == "on" ]]; then
						flock -x "$LOCK" php -r 'extension_loaded("raidkon_unified");' >/dev/null
					else
						flock -x "$LOCK" env PHP_INI_SCAN_DIR="$SCAN_OFF" php -r 'extension_loaded("raidkon_unified");' >/dev/null
					fi
				else
					if [[ "$mode" == "on" ]]; then
						php -r 'extension_loaded("raidkon_unified");' >/dev/null
					else
						env PHP_INI_SCAN_DIR="$SCAN_OFF" php -r 'extension_loaded("raidkon_unified");' >/dev/null
					fi
				fi
			done
		) &
		pids+=($!)
	done
	for pid in "${pids[@]}"; do
		wait "$pid" || true
	done
	end="$(now_ms)"
	printf '%-22s %6dms\n' "$label" "$((end - start))"
}

echo "--- A) parallel cold starts (как много PHP-процессов при --workers=N) ---"
run_cold_starts "ON  no-flock" on 0
run_cold_starts "OFF no-flock" off 0
echo
run_cold_starts "ON  flock-each" on 1
run_cold_starts "OFF flock-each" off 1
echo

echo "--- B) sequential cold start cost ---"
SEQ=40
start="$(now_ms)"
for ((i = 1; i <= SEQ; i++)); do php_on -r 'true;' >/dev/null; done
end="$(now_ms)"
on_seq=$((end - start))
printf 'ON  seq%d: %6dms  (avg %dms)\n' "$SEQ" "$on_seq" "$((on_seq / SEQ))"

start="$(now_ms)"
for ((i = 1; i <= SEQ; i++)); do php_off -r 'true;' >/dev/null; done
end="$(now_ms)"
off_seq=$((end - start))
printf 'OFF seq%d: %6dms  (avg %dms)\n' "$SEQ" "$off_seq" "$((off_seq / SEQ))"
echo

echo "--- C) codecept.sh pattern: flock держит весь lifetime воркера ---"
echo "(паттерн codecept.sh: flock -x … php vendor/bin/codecept …)"
echo "каждый воркер «работает» ${WORK_MS}ms; workers=$WORKERS"
pids=()
start="$(now_ms)"
for ((w = 1; w <= WORKERS; w++)); do
	( php -r "usleep(${WORK_MS} * 1000);" ) &
	pids+=($!)
done
for pid in "${pids[@]}"; do wait "$pid" || true; done
end="$(now_ms)"
printf 'no-flock parallel work: %6dms  (ожидание ~%dms = max)\n' "$((end - start))" "$WORK_MS"

pids=()
start="$(now_ms)"
for ((w = 1; w <= WORKERS; w++)); do
	( flock -x "$LOCK" php -r "usleep(${WORK_MS} * 1000);" ) &
	pids+=($!)
done
for pid in "${pids[@]}"; do wait "$pid" || true; done
end="$(now_ms)"
printf 'flock   parallel work: %6dms  (ожидание ~%dms = sum; как CODECEPT_FLOCK_RUNTIME=1)\n' \
	"$((end - start))" "$((WORK_MS * WORKERS))"
echo

echo "=== итог ==="
echo "Если ON заметно больше OFF (A/B) — cold start расширения тормозит воркеры."
echo "Если flock ≈ sum, а no-flock ≈ max (C) — шарды run-test сериализуются обходным flock"
echo "из‑за гонок bootstrap raidkon_unified (обходной flock в потребителях)."
echo "PASS: замеры выведены (это repro, не assert на порог)."
