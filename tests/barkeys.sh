#!/bin/sh
# The bars by keyboard (feature-bars-keyboard): MOD+B, Down picks the
# south bar (favourites), Right moves to the second item, Enter starts it.
# A HOME of its own: only foot and a harmless "Toucher" in favourites (the
# default list has Firefox, which would reach a running one elsewhere).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
H=$T/home
mkdir -p "$H/.config/panorama" "$H/.local/share/applications" "$T/none"
printf 'foot\ntoucher\n' > "$H/.config/panorama/launch"
printf '[Desktop Entry]\nType=Application\nName=Toucher\nExec=touch %s/launched\n' "$T" > "$H/.local/share/applications/toucher.desktop"
cp /usr/share/applications/foot.desktop "$H/.local/share/applications/" 2>/dev/null
HOME=$H XDG_CONFIG_HOME=$H/.config XDG_DATA_HOME=$H/.local/share XDG_DATA_DIRS=$T/none PANORAMA_MOD=alt PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 30 "$OUT/panorama" -s "sleep 2; wtype -M alt -k b -m alt; sleep 0.4; wtype -k Down; sleep 0.4; wtype -k Right; sleep 0.4; wtype -k Return; sleep 1.5
	wtype -M alt -k b -m alt; sleep 0.4; wtype -k Escape; sleep 0.3; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/st; kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ -f "$T/launched" ] && ok "MOD+B, Down, Right, Enter: the second favourite starts" || no "nothing started: $(grep -i 'launch\|bars' "$T/log" | tail -3)"
grep -q '^win ' "$T/st" && no "the first favourite (foot) started instead" || ok "the first one was passed over"
exit $fail
