#!/bin/sh
# Window frames drawn by Panorama (IDEAS 105): a win95 grid theme frames
# foot (it asks for server-side decorations). The app is sized for its
# frame; the close button closes; a double click on the title maximizes.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null && [ -x "$OUT/vptr" ] || { echo "skip frames.sh: no foot or vptr"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/g" "$T/cfg"
printf 'inherit: win95\nbehaviour:\n  layout: grid\n' > "$T/g/theme.yaml"
export PANORAMA_THEME="$T/g" XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
# three foots: a 2x2 grid with the clock; the newest in focus, top left
run() {
	timeout 40 "$OUT/panorama" -s "
		foot & sleep 1.5; foot & sleep 1.5; foot & sleep 2.5
		echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$2.before
		$1; sleep 1.5; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$2
		kill \$PANORAMA_PID" > "$T/$2.log" 2>&1
}
run "$OUT/vptr move 942 14 down up" close
run "$OUT/vptr move 600 14 down up down up" dbl
# win95 itself: the free layout; its title bar drags the window
PANORAMA_THEME=win95 timeout 40 "$OUT/panorama" -s "
	foot & sleep 2.5; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/drag.before
	$OUT/vptr move 400 92 down move 420 100 sleep 150 move 550 250 sleep 150 move 700 400 sleep 300 up; sleep 1
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/drag
	kill \$PANORAMA_PID" > "$T/drag.log" 2>&1
# X11 (no window manager draws its title): framed as well, when it allows
if command -v xterm >/dev/null && command -v Xwayland >/dev/null; then
	timeout 40 "$OUT/panorama" -s "
		sleep 2; xterm & sleep 3; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/x11.before
		$OUT/vptr move 942 14 down up; sleep 1.5; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/x11
		kill \$PANORAMA_PID" > "$T/x11.log" 2>&1
fi
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
# win95: a 22 px title bar and 1 px border, on a 1920x1080 canvas
[ "$(grep -c 'buffer=1918x1027' "$T/close.before")" = 3 ] && ok "a framed app is sized for its frame and the taskbar (1918x1027)" || no "sizes: $(grep -o 'buffer=[0-9x]*' "$T/close.before" | tr '\n' ' ')"
[ "$(grep -c '^win' "$T/close")" = 2 ] && ok "the frame's close button closes the window" || no "close: $(grep -c '^win' "$T/close") windows"
grep -q 'state=maximized focus=1' "$T/dbl" && ok "a double click on the title maximizes" || no "double click: $(grep '^win' "$T/dbl" | cut -c1-80)"
a=$(grep -o 'at=[0-9,-]*' "$T/drag.before"); b=$(grep -o 'at=[0-9,-]*' "$T/drag")
[ -n "$a" ] && [ -n "$b" ] && [ "$a" != "$b" ] && ok "free layout: the title bar drags the window ($a -> $b)" || no "drag: '$a' -> '$b'"
if [ -f "$T/x11.before" ]; then
	grep -q 'app=XTerm .*buffer=1918x1027' "$T/x11.before" && [ "$(grep -c '^win' "$T/x11")" = 0 ] &&
		ok "X11 (xterm): framed, sized for it, its close button closes" || no "x11: $(grep '^win' "$T/x11.before" | cut -c1-100); after: $(grep -c '^win' "$T/x11")"
fi
exit $fail
