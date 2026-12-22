#!/bin/sh
# Window sets (feature-workspaces), workspaces = on: A in set 1; MOD+F2
# shows set 2, B opens there; MOD+F1 back: A shows, B hidden; MOD+Shift+F2
# sends A to set 2. Off (the default): no sets, MOD+F1 is the app's.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip workspaces.sh: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
st() { echo "echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$1"; }
run() {
	rm -rf "$T/cfg"; mkdir -p "$T/cfg/panorama"; printf '%s\n' "$1" > "$T/cfg/panorama/config"
	XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
	timeout 40 "$OUT/panorama" -s "$2; kill \$PANORAMA_PID" > "$T/log" 2>&1
}
vis() { grep "^win .*app=$2 " "$T/$1" | grep -o 'state=[a-z]*'; }
run "workspaces = on" "foot --app-id=A & sleep 1.5
	wtype -M alt -k F2 -m alt; sleep 0.5; foot --app-id=B & sleep 1.5; $(st s2)
	wtype -M alt -k F1 -m alt; sleep 0.6; $(st s1)
	wtype -M alt -M shift -k F2 -m shift -m alt; sleep 0.6; $(st moved)
	wtype -M alt -k F2 -m alt; sleep 0.6; $(st s2b)"
[ "$(vis s2 A)" = state=hidden ] && [ "$(vis s2 B)" = state=front ] && grep -q '^layout .* set=2' "$T/s2" && ok "set 2: B there, A out of sight" || no "set 2: A $(vis s2 A) B $(vis s2 B)"
[ "$(vis s1 A)" = state=front ] && [ "$(vis s1 B)" = state=hidden ] && ok "MOD+F1: set 1 again, A back, B out of sight" || no "set 1: A $(vis s1 A) B $(vis s1 B)"
grep -q '^win .*app=A .* set=2' "$T/moved" && [ "$(vis moved A)" = state=hidden ] && ok "MOD+Shift+F2: A sent to set 2" || no "send: $(grep 'app=A' "$T/moved" | cut -c1-120)"
[ "$(vis s2b A)" != state=hidden ] && [ "$(vis s2b B)" != state=hidden ] && ok "set 2 holds A and B" || no "set 2 after: A $(vis s2b A) B $(vis s2b B)"
run "" "foot --app-id=A & sleep 1.5; wtype -M alt -k F2 -m alt; sleep 0.5; foot --app-id=B & sleep 1.5; $(st off)"
! grep -q 'set=' "$T/off" && [ "$(vis off A)" != state=hidden ] && ok "off (default): no sets, MOD+F2 changes nothing" || no "off: $(grep -c 'set=' "$T/off") set= lines; A $(vis off A)"
exit $fail
