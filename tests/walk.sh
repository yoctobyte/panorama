#!/bin/sh
# MOD+P held walks the recent-use order (feature-recent-walk): with A, B, C
# opened in that order (C in front), MOD+P brings B; MOD held with P P
# brings A; after that MOD+P returns to C (the one in front before the walk).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip walk.sh: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
st() { echo "echo get all | nc -U -q1 \$PANORAMA_STATE | grep 'state=front' | grep -o 'app=[A-Za-z]*' > $T/$1"; }
XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 40 "$OUT/panorama" -s "foot --app-id=A & sleep 1.2; foot --app-id=B & sleep 1.2; foot --app-id=C & sleep 1.5
	wtype -M alt -k p -m alt; sleep 0.8; $(st one)
	wtype -M alt -k p -m alt; sleep 0.8; $(st back)
	wtype -M alt -k p -k p -m alt; sleep 0.8; $(st two)
	wtype -M alt -k p -m alt; sleep 0.8; $(st after)
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ "$(cat "$T/one")" = app=B ] && ok "MOD+P: the previous app (B)" || no "one: $(cat "$T/one")"
[ "$(cat "$T/back")" = app=C ] && ok "MOD+P again: back to C" || no "back: $(cat "$T/back")"
[ "$(cat "$T/two")" = app=A ] && ok "MOD held, P P: two back (A)" || no "two: $(cat "$T/two")"
[ "$(cat "$T/after")" = app=C ] && ok "after the walk MOD+P returns to the one in front before it (C)" || no "after: $(cat "$T/after")"
exit $fail
