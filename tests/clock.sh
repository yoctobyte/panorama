#!/bin/sh
# The clock in front (feature-clock-time-services): with the clock app the
# only window it is in front; its child gathers timers, services and failed
# units into a file within seconds; the agenda file is read (an entry for
# tomorrow puts a dot in the month: not checked here, seen by eye).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg/panorama" "$T/run"; chmod 700 "$T/run"
printf '%s 18:00 Dinner\n' "$(date -d tomorrow +%F 2>/dev/null || date +%F)" > "$T/cfg/panorama/agenda"
XDG_RUNTIME_DIR=$T/run XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 \
timeout 30 "$OUT/panorama" -s "sleep 5; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/state; cp $T/run/panorama-clock-* $T/info 2>/dev/null; kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q '^win .*app=panorama-clock .*state=front' "$T/state" && ok "clock: alone, it is in front" || no "clock not in front: $(grep '^win' "$T/state")"
grep -q '^S	[0-9]*	[0-9]*' "$T/info" 2>/dev/null && ok "clock: timers and services gathered by its child ($(grep -c '^T' "$T/info") timers)" || no "no info file: $(ls "$T/run")"
exit $fail
