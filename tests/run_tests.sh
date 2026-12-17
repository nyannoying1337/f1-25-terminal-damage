#!/usr/bin/env bash
# Builds and runs the standalone test programs tests/*.cpp on Linux (run_tests.ps1 is the Windows one). A test passes
# when it builds without a warning and exits with 0.
#   tests/run_tests.sh [test ...]      names without .cpp, "_test" may be left out; default: all
# Needs zig 0.15.2 (PATH or $ZIG) and wine (PATH or $WINE). Nothing is written into the repository: executables and
# logs go to ${TMPDIR:-/tmp}/terminal-damage-tests.
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
ZIG=${ZIG:-zig}; WINE=${WINE:-wine}; JOBS=${JOBS:-$(nproc)}; TIMEOUT_S=${TIMEOUT_S:-120}
export OUT=${TMPDIR:-/tmp}/terminal-damage-tests ZIG WINE TIMEOUT_S
export WINEPREFIX=${WINEPREFIX:-$OUT/wine} WINEDEBUG=-all WINEDLLOVERRIDES="winemenubuilder.exe,mscoree,mshtml=" DISPLAY= WAYLAND_DISPLAY=
for t in "$ZIG" "$WINE"; do command -v "$t" >/dev/null || { echo "not found: $t" >&2; exit 2; }; done
mkdir -p "$OUT"; rm -f "$OUT"/*.result
names=()
if [ $# -eq 0 ]; then for f in tests/*_test.cpp; do names+=("$(basename "$f" .cpp)"); done
else for n in "$@"; do n=${n%.cpp}; [ -f "tests/$n.cpp" ] || n=${n}_test; names+=("$n"); done; fi
build() {
    "$ZIG" c++ -target x86_64-windows-gnu -std=c++23 -O1 -Wall -Wextra -Imod/native/include -o "$OUT/$1.exe" "tests/$1.cpp" \
        > "$OUT/$1.log" 2>&1 || { echo "FAIL build" > "$OUT/$1.result"; return; }
    grep -q 'warning:' "$OUT/$1.log" && echo "FAIL warning" > "$OUT/$1.result"
}
run() {
    [ -e "$OUT/$1.result" ] && return
    (timeout "$TIMEOUT_S" "$WINE" "$OUT/$1.exe" >> "$OUT/$1.log" 2>&1) && echo ok > "$OUT/$1.result" || echo "FAIL run" > "$OUT/$1.result"
}
export -f build run
printf '%s\n' "${names[@]}" | xargs -P "$JOBS" -I{} bash -c 'build {}'
"$WINE" wineboot -u >/dev/null 2>&1
# Some tests sleep and read the clock: a few at a time.
printf '%s\n' "${names[@]}" | xargs -P 4 -I{} bash -c 'run {}'
failed=0
for n in "${names[@]}"; do
    r=$(cat "$OUT/$n.result")
    [ "$r" = ok ] || { failed=$((failed + 1)); echo "$r: $n"; tail -12 "$OUT/$n.log" | sed 's/^/    /'; }
done
echo "$((${#names[@]} - failed)) of ${#names[@]} tests passed"
[ "$failed" -eq 0 ]
