#!/bin/sh
# Shared cells (IDEAS 68): six apps on a 2x2 grid share a cell four ways.
# A quarter tile dragged (no MOD: a tile is Panorama's, 93) takes a whole
# cell; a plain click on a quarter still opens its shared cell (82).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${PANORAMA_OUT:-$ROOT/work/build/ref}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg/panorama"; echo 'layout = grid' > "$T/cfg/panorama/config"
export XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
timeout 60 "$OUT/panorama" -s "
	s() { echo get all | nc -U -q1 \$PANORAMA_STATE > $T/\$1; }
	for i in 1 2 3 4 5 6; do foot -T t\$i & sleep 0.7; done; sleep 1.5
	wtype -M alt -k bracketleft -m alt; sleep 1.5; s a
	$OUT/vptr move 1200 675 down move 1230 690 sleep 150 move 1350 400 sleep 150 move 1440 270 sleep 300 up; sleep 1.5; s b
	$OUT/vptr move 1680 675 down sleep 100 up; sleep 1.5; s c
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q '^win id=3 .*cell=1,1,1 sub=1 ' "$T/a" && ok "six apps on 2x2: a cell shared" || { no "setup: $(grep -o 'id=[0-9]* .*cell=[^ ]* sub=[0-9]' "$T/a" | tr '\n' ';')"; exit 1; }
grep -q '^win id=3 .*state=tile focus=1 .*cell=0,1,1 sub=0 ' "$T/b" && ok "a quarter dragged (no MOD) takes a whole cell" || no "drag: $(grep '^win id=3' "$T/b")"
grep -q 'state=shared' "$T/b" && ! grep -q 'state=shared' "$T/c" && ok "a click on a quarter opens the shared cell" || no "click: $(grep -c 'state=shared' "$T/c") still shared"
exit $fail
