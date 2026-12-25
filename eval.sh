#!/usr/bin/env bash
# The evaluator for the M1 gate (agents/program.md).
#
#   ./eval.sh fast    build, unit tests, fairness proof, sim n=2000
#   ./eval.sh full    every gate row, one PASS/FAIL/MANUAL line each
#
# Extra options go to the fairness proof and the balance sim, to try a rule
# change or to show that the gate can fail:   ./eval.sh full --deadline 9
#
# Env (all optional):
#   CODAM_TOOLCHAIN    dir holding raylib-native/, raylib-web/, emsdk/
#   RAYLIB_NATIVE_SRC  raylib src/ built for desktop
#   RAYLIB_WEB_SRC     raylib src/ built for web
#   EMSDK_ENV          emsdk_env.sh (not needed if emcc is already on PATH)
#   EVAL_JOBS          cores to use (default: fast 1, full all of them)
#   CHROME, CHROME_FLAGS, CXX
set -u
cd "$(dirname "$0")" || exit 2
ROOT=$PWD

MODE=${1:-fast}
[ $# -gt 0 ] && shift
case $MODE in fast|full) ;; *) echo "usage: ./eval.sh fast|full [sim options]" >&2; exit 2 ;; esac
RULES=("$@")

TC=${CODAM_TOOLCHAIN:-/goinfre/hkonstan/codam-toolchain}
RAYLIB_NATIVE_SRC=${RAYLIB_NATIVE_SRC:-$TC/raylib-native/src}
RAYLIB_WEB_SRC=${RAYLIB_WEB_SRC:-$TC/raylib-web/src}
EMSDK_ENV=${EMSDK_ENV:-$TC/emsdk/emsdk_env.sh}
CXX=${CXX:-g++}
if [ -n "${EVAL_JOBS:-}" ]; then JOBS=$EVAL_JOBS
elif [ "$MODE" = fast ]; then JOBS=1
else JOBS=$(nproc); fi

# Unseen seeds: the tuning range is i*7919+11 for small i (below 2^28); this
# one starts at 2^40 and is never used for tuning.
UNSEEN=1099511627776
FUZZ_RUNS=100000

B=$ROOT/build/eval
LOG=$B/log
mkdir -p "$B/obj" "$LOG"
rm -f "$LOG"/*
SECONDS=0

# --- build ---------------------------------------------------------------------
BASE="-std=c++17 -Wall -Wextra"
SAN="-O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
CORE="src/core/engine.cpp src/core/engine_combat.cpp src/core/combat.cpp src/core/daily.cpp src/core/content.cpp src/core/save.cpp"
NEWEST_HEADER=$(ls -t src/*/*.h sim/*.h tests/*.h | head -1)

slot() { while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done; }

# obj VARIANT SOURCE FLAGS...   (skipped when the object is newer than its inputs)
obj() {
	local out; out=$B/obj/$1-$(echo "$2" | tr / _).o
	local src=$2; shift 2
	[ "$out" -nt "$src" ] && [ "$out" -nt "$NEWEST_HEADER" ] && [ "$out" -nt eval.sh ] && return
	slot
	( $CXX $BASE "$@" -c "$src" -o "$out" 2>"$LOG/cc-$(basename "$out").log" || { rm -f "$out"; touch "$LOG/cc-failed"; } ) &
}

# link VARIANT BINARY "SOURCES" FLAGS...
link() {
	local v=$1 bin=$2 srcs=$3; shift 3
	local objs=() s
	for s in $srcs; do objs+=("$B/obj/$v-$(echo "$s" | tr / _).o"); done
	$CXX "${objs[@]}" -o "$B/$bin" "$@" 2>"$LOG/link-$bin.log" || touch "$LOG/cc-failed"
}

build() {
	local s
	for s in $CORE sim/main.cpp sim/play.cpp tests/fairness.cpp tests/combat.cpp tests/daily.cpp; do obj opt "$s" -O2; done
	if [ "$MODE" = fast ]; then
		for s in $CORE src/ui/cellgrid.cpp tests/unit.cpp; do obj dbg "$s" -O0; done
	else
		for s in $CORE src/ui/cellgrid.cpp tests/unit.cpp tests/fuzz.cpp tests/combat.cpp tests/daily.cpp; do obj san "$s" $SAN; done
		for s in tests/solve.cpp; do obj opt "$s" -O2; done
	fi
	NATIVE=0
	if [ -f "$RAYLIB_NATIVE_SRC/libraylib.a" ]; then
		NATIVE=1
		for s in src/ui/app.cpp src/ui/cellgrid.cpp; do obj opt "$s" -O2 -I"$RAYLIB_NATIVE_SRC"; done
	fi
	wait
	[ -e "$LOG/cc-failed" ] && return 1

	link opt codam-sim  "$CORE sim/main.cpp" -pthread
	link opt codam-play "$CORE sim/play.cpp"
	link opt fairness   "$CORE tests/fairness.cpp" -pthread
	link opt combat     "$CORE tests/combat.cpp" -pthread
	link opt daily      "$CORE tests/daily.cpp" -pthread
	if [ "$MODE" = fast ]; then
		link dbg unit "$CORE src/ui/cellgrid.cpp tests/unit.cpp"
	else
		link san unit "$CORE src/ui/cellgrid.cpp tests/unit.cpp" $SAN
		link san fuzz "$CORE tests/fuzz.cpp" $SAN
		link san combat-san "$CORE tests/combat.cpp" $SAN -pthread
		link san daily-san "$CORE tests/daily.cpp" $SAN -pthread
		link opt solve "$CORE tests/solve.cpp"
	fi
	if [ $NATIVE = 1 ]; then
		link opt codam "$CORE src/ui/app.cpp src/ui/cellgrid.cpp" -L"$RAYLIB_NATIVE_SRC" -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
	else
		echo "note: no desktop raylib at $RAYLIB_NATIVE_SRC, native game not built"
	fi
	[ ! -e "$LOG/cc-failed" ]
}

if ! build; then
	cat "$LOG"/cc-*.log "$LOG"/link-*.log 2>/dev/null | head -40
	echo "FAIL  build"
	exit 1
fi
BUILD_S=$SECONDS

# --- checks ----------------------------------------------------------------------
# run NAME command...   output in $LOG/NAME, exit status in $LOG/NAME.rc
run() {
	local name=$1; shift
	local t=$SECONDS
	"$@" >"$LOG/$name" 2>&1
	echo $? >"$LOG/$name.rc"
	echo $((SECONDS - t)) >"$LOG/$name.s"
}
passed() { [ "$(cat "$LOG/$1.rc" 2>/dev/null)" = 0 ]; }

# Allocation back-traces triple the fuzz time and only matter once something has
# already been found: rerun the failing --start without this to get them.
export ASAN_OPTIONS=${ASAN_OPTIONS:-malloc_context_size=0:quarantine_size_mb=8}

unit_tests() {
	rm -rf "$B/tmp" && mkdir -p "$B/tmp" && cd "$B/tmp" && "$B/unit"
}

fuzz_shards() {
	local per=1000
	seq 0 $per $((FUZZ_RUNS - 1)) | xargs -P "$JOBS" -I{} "$B/fuzz" --start {} --count $per
}

FAILED=0
row() { # row PASS|FAIL|MANUAL name detail
	printf '%-6s  %-18s %s\n' "$1" "$2" "$3"
	[ "$1" = FAIL ] && FAILED=1
}
verdict() { if "$@"; then echo PASS; else echo FAIL; fi; }

[ ${#RULES[@]} -gt 0 ] && echo "note: non-shipped rules for fairness and balance: ${RULES[*]}"

if [ "$MODE" = fast ]; then
	run unit unit_tests
	run fairness "$B/fairness" --jobs "$JOBS" "${RULES[@]}"
	run balance "$B/codam-sim" --gate -n 2000 --jobs "$JOBS" "${RULES[@]}"
	run combat "$B/combat" --rules --proof 2000 --fuzz 5000 --jobs "$JOBS"
	run newbalance "$B/codam-sim" --new-combat --gate -n 2000 --jobs "$JOBS"
	run daily "$B/daily" --rules --proof 2000 --fuzz 5000 --jobs "$JOBS"
	run dailybalance "$B/codam-sim" --daily --gate -n 2000 --jobs "$JOBS"
	row "$(verdict passed unit)" "unit tests" "$(tail -1 "$LOG/unit")"
	row "$(verdict passed fairness)" "fairness proof" "$(grep -E '^  product' "$LOG/fairness" | sed 's/^ *//')"
	row "$(verdict passed balance)" "balance n=2000" "(early warning; the gate uses n=20000)"
	sed 1d "$LOG/balance"
	row "$(verdict passed combat)" "new combat, rules" "$(tail -1 "$LOG/combat")"
	row "$(verdict passed newbalance)" "new combat, n=2000" "(early warning; the gate uses n=20000)"
	sed 1d "$LOG/newbalance"
	row "$(verdict passed daily)" "daily rules" "$(tail -1 "$LOG/daily")"
	row "$(verdict passed dailybalance)" "daily rules, n=2000" "(early warning; the gate uses n=20000)"
	sed 1d "$LOG/dailybalance"
	for n in unit fairness combat daily; do passed $n || grep -E 'FAIL|BROKEN|unknown|unbeatable' "$LOG/$n" | head -8; done
	echo "time: build ${BUILD_S}s, total ${SECONDS}s"
	exit $FAILED
fi

# The web build is what ships, so the browser rows test a fresh one.  -B because
# the Makefile does not track headers.
T_WEB=$SECONDS
WEB_OK=0
if ! command -v emcc >/dev/null && [ -f "$EMSDK_ENV" ]; then
	# shellcheck disable=SC1090
	source "$EMSDK_ENV" >/dev/null 2>&1
fi
if command -v emcc >/dev/null && command -v node >/dev/null; then
	rm -rf build/web build/web-new
	make -B -j2 web web-new RAYLIB_WEB_SRC="$RAYLIB_WEB_SRC" >"$LOG/webbuild" 2>&1 && WEB_OK=1
else
	echo "emcc or node not found (set EMSDK_ENV)" >"$LOG/webbuild"
fi
WEB_S=$((SECONDS - T_WEB))

SIM_JOBS=$((JOBS > 1 ? JOBS / 2 : 1))
start() { if [ "$JOBS" -gt 1 ]; then run "$@" & else run "$@"; fi; }
WEB_JOBS=${WEB_JOBS:-$((JOBS > 1 ? JOBS : 1))}
if [ $WEB_OK = 1 ]; then
	start browser node tests/web/run.mjs --web build/web --solve "$B/solve" --out "$B/web" --jobs "$WEB_JOBS"
fi
start fairness "$B/fairness" --jobs "$SIM_JOBS" "${RULES[@]}"
start unit unit_tests
start balance "$B/codam-sim" --gate -n 20000 --jobs "$SIM_JOBS" "${RULES[@]}"
[ ${#RULES[@]} -eq 0 ] && start gear "$B/codam-sim" --gear-curve -n 5000 --jobs "$SIM_JOBS"
start unseen "$B/codam-sim" --gate -n 20000 --seed-offset $UNSEEN --jobs "$SIM_JOBS" "${RULES[@]}"
start fuzz fuzz_shards
wait
# The daily rules, a switch in today's game.  Its pages are tested with the rest.
start daily "$B/daily" --rules --proof 20000 --fuzz 100000 --jobs "$SIM_JOBS"
start dailysan "$B/daily-san" --rules --proof 300 --fuzz 5000 --jobs "$SIM_JOBS"
start dailybalance "$B/codam-sim" --daily --gate -n 20000 --jobs "$SIM_JOBS"
start dailyunseen "$B/codam-sim" --daily --gate -n 20000 --seed-offset $UNSEEN --jobs "$SIM_JOBS"
start dailygear "$B/codam-sim" --daily --gear-curve -n 5000 --jobs "$SIM_JOBS"
wait
# The separate version with the new combat: its own proof, bands and pages.
if [ $WEB_OK = 1 ]; then
	start newbrowser node tests/web/run.mjs --new-combat --web build/web-new --solve "$B/solve" --out "$B/web-new" --jobs "$WEB_JOBS"
fi
start combat "$B/combat" --rules --proof 20000 --jobs "$SIM_JOBS"
start combatsan "$B/combat-san" --rules --proof 200 --fuzz 20000 --jobs "$SIM_JOBS"
start newbalance "$B/codam-sim" --new-combat --gate -n 20000 --jobs "$SIM_JOBS"
start newunseen "$B/codam-sim" --new-combat --gate -n 20000 --seed-offset $UNSEEN --jobs "$SIM_JOBS"
wait

echo
row "$(verdict passed fairness)" "fairness proof" "$(grep -E '^  product' "$LOG/fairness" | sed 's/^ *//')"
grep -E 'days to spare|unbeatable|FAILS|mismatch' "$LOG/fairness" | head -5 | sed 's/^ */        /'
for n in balance unseen; do
	name="balance n=20000"; [ $n = unseen ] && name="unseen seeds"
	row "$(verdict passed $n)" "$name" "$(head -1 "$LOG/$n")"
	sed 1d "$LOG/$n" | sed 's/^/      /'
done

if [ ${#RULES[@]} -eq 0 ]; then
	row "$(verdict passed gear)" "gear" "every piece helps, and all six win every run"
	sed 1d "$LOG/gear" | sed 's/^/      /'
fi

engine_ok() { passed unit && passed fuzz; }
FUZZ_DONE=$(awk '/^fuzz: runs/ { split($3, r, /\.\./); n += r[2] - r[1] + 1 } END { print n + 0 }' "$LOG/fuzz")
[ "$FUZZ_DONE" = "$FUZZ_RUNS" ] || echo 1 >"$LOG/fuzz.rc"
row "$(verdict engine_ok)" "engine" "$(tail -1 "$LOG/unit"); $FUZZ_DONE/$FUZZ_RUNS random-action runs, ASan+UBSan"
passed unit || grep -E 'FAIL|ERROR|runtime error' "$LOG/unit" | head -8 | sed 's/^/        /'
passed fuzz || grep -E '^fuzz: run [0-9]|ERROR|runtime error|SUMMARY' "$LOG/fuzz" | head -8 | sed 's/^/        /'

pages() { # pages LOGNAME PREFIX
	local r total bad
	for r in browser persistence; do
		total=$(grep -c "^CHECK $r " "$LOG/$1" 2>/dev/null); total=${total:-0}
		bad=$(grep -c "^CHECK $r FAIL" "$LOG/$1" 2>/dev/null); bad=${bad:-0}
		if [ $WEB_OK != 1 ]; then
			row FAIL "$2$r" "web build unavailable: $(tail -1 "$LOG/webbuild")"
		elif [ "$total" = 0 ]; then
			row FAIL "$2$r" "browser harness did not report: $(tail -1 "$LOG/$1")"
		else
			row "$(verdict test "$bad" = 0)" "$2$r" "$((total - bad))/$total checks"
			grep "^CHECK $r " "$LOG/$1" | sed "s/^CHECK $r /        /"
		fi
	done
}
pages browser ""

echo
echo "the daily rules (a switch in the settings):"
for n in daily dailysan; do
	name="rules and proof"; [ $n = dailysan ] && name="with ASan+UBSan"
	row "$(verdict passed $n)" "$name" "$(tail -1 "$LOG/$n")"
	passed $n || grep -E 'FAIL|ERROR|runtime error' "$LOG/$n" | sort | uniq -c | head -8 | sed 's/^/        /'
done
for n in dailybalance dailyunseen dailygear; do
	case $n in dailybalance) name="balance n=20000" ;; dailyunseen) name="unseen seeds" ;; *) name="gear" ;; esac
	row "$(verdict passed $n)" "$name" "$(head -1 "$LOG/$n")"
	sed 1d "$LOG/$n" | sed 's/^/      /'
done

echo
echo "the separate version with the new combat:"
for n in combat combatsan; do
	name="rules and proof"; [ $n = combatsan ] && name="with ASan+UBSan"
	row "$(verdict passed $n)" "$name" "$(tail -1 "$LOG/$n")"
	passed $n || grep -E 'FAIL|ERROR|runtime error' "$LOG/$n" | sort | uniq -c | head -8 | sed 's/^/        /'
done
for n in newbalance newunseen; do
	name="balance n=20000"; [ $n = newunseen ] && name="unseen seeds"
	row "$(verdict passed $n)" "$name" "$(head -1 "$LOG/$n")"
	sed 1d "$LOG/$n" | sed 's/^/      /'
done
pages newbrowser "new "
echo

row MANUAL "blind playtest" "5 fresh agents via build/eval/codam-play (--session FILE new)"
row MANUAL "stability" "3 all-green rounds in a row with no new P0/P1 (see results.tsv)"

printf '\ntime: build %ss, web build %ss, checks %ss (' "$BUILD_S" "$WEB_S" $((SECONDS - T_WEB - WEB_S))
for n in fairness unit balance gear unseen fuzz browser combat combatsan newbalance newunseen newbrowser daily dailysan dailybalance dailyunseen dailygear; do
	[ -f "$LOG/$n.s" ] && printf '%s %ss ' "$n" "$(cat "$LOG/$n.s")"
done
printf ')\nlogs: %s   screenshots: %s\n' "$LOG" "$B/web"
exit $FAILED
