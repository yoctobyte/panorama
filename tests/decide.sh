#!/bin/sh
# The owner's open questions, ready as settings (decide- tickets):
# children = per_window: a child mark (MOD+K) belongs to the window that
# was in front before; scene 3 shows only that window's children.
# big_blocks = marked (grid layout): marked windows grow together.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip decide.sh: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
run() {   # config, script
	rm -rf "$T/cfg"; mkdir -p "$T/cfg/panorama"; printf '%s\n' "$1" > "$T/cfg/panorama/config"
	XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
	timeout 40 "$OUT/panorama" -s "foot --app-id=A & sleep 1.2; foot --app-id=B & sleep 1.2; foot --app-id=C & sleep 1.5
		$2
		echo get all | nc -U -q1 \$PANORAMA_STATE > $T/st; kill \$PANORAMA_PID" > "$T/log" 2>&1
}
shown() { grep '^win ' "$T/st" | grep -v 'state=hidden' | grep -o 'app=[ABC]' | sort | tr -d '\n'; }
# C is marked for B; A for C; then B in front, scene 3
KEYS="wtype -M alt -k k -m alt; sleep 0.4
		wtype -M alt -k p -k p -m alt; sleep 0.6; wtype -M alt -k k -m alt; sleep 0.4
		wtype -M alt -k p -k p -m alt; sleep 0.6; wtype -M alt -k 3 -m alt; sleep 0.8"
run "children = per_window" "$KEYS"
[ "$(shown)" = "app=Bapp=C" ] && ok "children=per_window: B in front shows its own child C, not A" || no "per_window shows: $(shown) $(grep '^win ' "$T/st" | cut -c1-90)"
run "children = shared" "$KEYS"
[ "$(shown)" = "app=Aapp=Bapp=C" ] && ok "children=shared (today): every marked child shows" || no "shared shows: $(shown)"
# big blocks: A and C marked, grid layout, grow C: A grows too
run "layout = grid
big_blocks = marked" "wtype -M alt -k s -m alt; sleep 0.3; wtype -M alt -k p -k p -m alt; sleep 0.6; wtype -M alt -k s -m alt; sleep 0.3
		wtype -M alt -k equal -m alt; sleep 0.8"
ka=$(grep '^win .*app=A ' "$T/st" | grep -o 'cell=[0-9]*,[0-9]*,[0-9]*' | cut -d, -f3)
kc=$(grep '^win .*app=C ' "$T/st" | grep -o 'cell=[0-9]*,[0-9]*,[0-9]*' | cut -d, -f3)
kb=$(grep '^win .*app=B ' "$T/st" | grep -o 'cell=[0-9]*,[0-9]*,[0-9]*' | cut -d, -f3)
[ -n "$ka" ] && [ "$ka" = "$kc" ] && [ "$ka" -gt "$kb" ] && ok "big_blocks=marked: the marked A and C grow together (k=$ka; B k=$kb)" || no "big blocks: A=$ka C=$kc B=$kb"
exit $fail
