#!/bin/sh
# Fallback B (feature-x11-wm-mode): panorama-x11 on a plain X server
# (Xvfb): windows on the auto grid, the newest the big block; a click on a
# tile takes it to the front; Super+Q closes the focused one; a second
# window manager is refused.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
WM=$OUT/panorama-x11
for t in Xvfb xterm xdotool; do command -v $t >/dev/null || { echo "skip x11wm.sh: no $t"; exit 0; }; done
[ -x "$WM" ] || { echo "skip x11wm.sh: no panorama-x11"; exit 0; }
T=$(mktemp -d)
D=:$((90 + $$ % 100))
Xvfb $D -screen 0 1920x1080x24 -nolisten tcp > "$T/xvfb.log" 2>&1 &
XV=$!
trap 'kill $XV 2>/dev/null; rm -rf "$T"' EXIT
export DISPLAY=$D
i=0; while ! xdotool getdisplaygeometry >/dev/null 2>&1 && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
"$WM" > "$T/wm.log" 2>&1 &
WP=$!
trap 'kill $WP $XV 2>/dev/null; rm -rf "$T"' EXIT
sleep 0.5
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
geo() { xdotool search --class "$1" 2>/dev/null | head -1 | xargs -r xdotool getwindowgeometry --shell 2>/dev/null | tr '\n' ' '; }
xterm -class TermA -e sleep 60 2>/dev/null & sleep 1
xterm -class TermB -e sleep 60 2>/dev/null & sleep 1
xterm -class TermC -e sleep 60 2>/dev/null & sleep 1.5
A=$(geo TermA); C=$(geo TermC)
wa=$(echo "$A" | sed -n 's/.*WIDTH=\([0-9]*\).*/\1/p'); wc=$(echo "$C" | sed -n 's/.*WIDTH=\([0-9]*\).*/\1/p')
[ -n "$wa" ] && [ -n "$wc" ] && [ "$wc" -gt $((wa * 2)) ] && ok "three xterms on the grid: the newest the big block ($wc px vs $wa px)" || no "sizes: A $A / C $C"
# a click on A: to the front
ax=$(echo "$A" | sed -n 's/.*X=\([0-9]*\).*/\1/p'); ay=$(echo "$A" | sed -n 's/.*Y=\([0-9]*\).*/\1/p')
xdotool mousemove $((ax + 20)) $((ay + 20)) click 1; sleep 1
wa2=$(geo TermA | sed -n 's/.*WIDTH=\([0-9]*\).*/\1/p')
[ -n "$wa2" ] && [ "$wa2" -gt $((wa * 2)) ] && ok "a click on a tile takes it to the front ($wa2 px)" || no "after the click A is $wa2 px"
# Super+Q closes the focused one (A)
xdotool key super+q; sleep 1
[ -z "$(xdotool search --class TermA 2>/dev/null)" ] && ok "Super+Q closes the focused window" || no "TermA still there"
"$WM" > "$T/wm2.log" 2>&1; grep -q "another window manager" "$T/wm2.log" && ok "a second window manager is refused" || no "second WM: $(cat "$T/wm2.log")"
xdotool key super+shift+e; sleep 0.5
kill -0 $WP 2>/dev/null && { no "Super+Shift+E did not end it"; kill $WP; } || ok "Super+Shift+E ends it"
exit $fail
