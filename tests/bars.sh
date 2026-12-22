#!/bin/sh
# Bars and the pointer (IDEAS 103) and resizing by the border (102):
#  - resting at the edge opens the bar
#  - a drag that started in an app and rests at the edge does not: the
#    app keeps its pointer
#  - free layout: dragging a window's border scales it, the opposite side
#    stays; a drag inside does not
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
BIN=$OUT/panorama V=$OUT/vptr
command -v python3 >/dev/null && python3 -c 'import PIL' 2>/dev/null || { echo "skip bars.sh: no python3 PIL"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/free/panorama" && echo 'layout = free' > "$T/free/panorama/config"
export PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
XDG_CONFIG_HOME="$ROOT/work/test-config" timeout 30 "$BIN" -s "
	foot & sleep 2.5
	$V move 400 500 sleep 400; grim $T/none.png
	$V down sleep 50 move 200 500 move 1 500 sleep 800; grim $T/drag.png; $V up
	$V move 400 500 sleep 400 move 1 500 sleep 800; grim $T/rest.png
	kill \$PANORAMA_PID" > "$T/log1" 2>&1
XDG_CONFIG_HOME="$T/free" timeout 30 "$BIN" -s "
	t() { echo get all | nc -U -q1 \$PANORAMA_STATE | grep -o 'tile=[0-9x]*'; }
	foot & sleep 2.5; t > $T/s0
	$V move 1115 356 sleep 100 down sleep 50 move 1300 356 sleep 50 move 1500 356 sleep 300 up sleep 600; t > $T/s1
	$V move 900 400 sleep 100 down sleep 50 move 950 450 up sleep 400; t > $T/s2
	kill \$PANORAMA_PID" > "$T/log2" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
px() { python3 -c "from PIL import Image; print(Image.open('$1').convert('RGB').getpixel((150, 700)))"; }
n=$(px "$T/none.png"); d=$(px "$T/drag.png"); r=$(px "$T/rest.png")
[ "$r" != "$n" ] && ok "resting at the edge opens the bar" || no "rest: $r (no bar: $n)"
[ "$d" = "$n" ] && ok "an app's drag resting at the edge: no bar, the app keeps the pointer" || no "drag: $d (no bar: $n)"
[ "$(cat "$T/s0")" = "tile=960x540" ] && [ "$(cat "$T/s1")" = "tile=1345x757" ] && ok "free layout: the right border dragged 385 px: 385 px wider, the shape kept" ||
	no "border: $(cat "$T/s0") -> $(cat "$T/s1")"
[ "$(cat "$T/s2")" = "$(cat "$T/s1")" ] && ok "a drag inside the window does not resize it" || no "inside: $(cat "$T/s2")"
exit $fail
