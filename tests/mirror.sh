#!/bin/sh
# The state API's native mirrors (IDEAS 89): a Wayland app follows its own
# tile through panorama-tile-v1; an X11 app finds it in _PANORAMA_TILE.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
XDG=$(pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
wayland-scanner client-header "$ROOT/protocol/panorama-tile-v1.xml" "$T/panorama-tile-v1-client-protocol.h" &&
wayland-scanner private-code "$ROOT/protocol/panorama-tile-v1.xml" "$T/tile.c" &&
wayland-scanner client-header "$XDG" "$T/xdg-shell-client-protocol.h" &&
wayland-scanner private-code "$XDG" "$T/xdg.c" &&
cc -I"$T" "$ROOT/tests/tile_client.c" "$T/tile.c" "$T/xdg.c" $(pkg-config --cflags --libs wayland-client) -o "$T/tile" ||
	{ echo "FAIL mirror: test client did not build"; exit 1; }
export XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
mkdir -p "$T/cfg"
X11=""
command -v xterm >/dev/null && command -v xprop >/dev/null && command -v Xwayland >/dev/null && X11=1
timeout 40 "$OUT/panorama" -s "
	$T/tile 9 > $T/tile.log 2>&1 & sleep 2
	wtype -M alt f -m alt; sleep 1.5
	wtype -M alt f -m alt; sleep 1.5
	${X11:+xterm & sleep 3; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/state;
	id=\$(sed -n 's/.*app=XTerm .* x11=\(0x[0-9a-f]*\).*/\1/p' $T/state); xprop -id \$id _PANORAMA_TILE > $T/xprop 2>&1}
	sleep 1; kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q '^win .*app=tile-client .*state=front' "$T/tile.log" && grep -q '^win .*app=tile-client .*state=fullscreen' "$T/tile.log" &&
	ok "Wayland: the app hears its own tile (front, full screen, front) through panorama-tile-v1" ||
	no "tile lines: $(cut -c1-80 "$T/tile.log" | tr '\n' '|')"
[ "$(grep -c '^win' "$T/tile.log")" -ge 3 ] && ok "Wayland: a line on each change ($(grep -c '^win' "$T/tile.log"))" || no "only $(grep -c '^win' "$T/tile.log") lines"
if [ -n "$X11" ]; then
	grep -q '_PANORAMA_TILE(STRING) = "win .*app=XTerm' "$T/xprop" && ok "X11: the window's _PANORAMA_TILE property" || no "xprop: $(cat "$T/xprop")"
fi
exit $fail
