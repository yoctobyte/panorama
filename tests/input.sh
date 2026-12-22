#!/bin/sh
# Input rules (IDEAS 93): only the window in focus takes app input; a right
# click on another window opens Panorama's menu (Duplicate starts a copy);
# a left click on a smaller tile swaps it into the front.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export XDG_CONFIG_HOME="$ROOT/work/test-config" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
wins='n=0; for i in $(seq 50); do n=$(echo get all | nc -U -q1 $PANORAMA_STATE | grep -c "^win"); [ "$n" -ge $1 ] && break; sleep 0.2; done'
timeout 40 "$BIN" -s "
	w() { $wins; }
	foot & w 1; foot & w 2; foot & w 3; sleep 0.5
	wlrctl pointer move -5000 -5000; wlrctl pointer move 1680 135; sleep 0.3
	wlrctl pointer click right; sleep 0.5
	wlrctl pointer move 40 90; sleep 0.3; wlrctl pointer click left; w 4; sleep 0.5
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/a
	wlrctl pointer move -5000 -5000; wlrctl pointer move 1680 405; sleep 0.3; wlrctl pointer click left; sleep 0.8
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/b
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ "$(grep -c '^win' "$T/a")" = 4 ] && ok "right click on a tile: menu, Duplicate starts a copy" || no "duplicate: $(grep -c '^win' "$T/a") windows"
grep -q '^win id=2 .*state=front focus=1' "$T/b" && ok "left click on a smaller tile: it swaps into the front" || no "promote: $(grep -o 'id=[0-9].*state=[a-z]* focus=1' "$T/b")"
exit $fail
