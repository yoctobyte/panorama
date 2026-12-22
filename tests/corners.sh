#!/bin/sh
# The corners (feature-corners, behaviour.corners): resting in one opens
# what people expect there: top left the overview, top right the power
# popup, bottom right the calendar, bottom left search (the default theme
# has no start menu); a quick pass through a corner opens nothing; win95
# turns them off.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null && [ -x "$OUT/vptr" ] || { echo "skip corners.sh: no foot or vptr"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
run() {   # theme, name
	mkdir -p "$T/c-$2"
	PANORAMA_THEME=$1 PANORAMA_SIZE=1920x1080 XDG_CONFIG_HOME="$T/c-$2" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
	timeout 40 "$OUT/panorama" -s "foot & sleep 2
		$OUT/vptr move 1919 0; sleep 0.1; $OUT/vptr move 900 500; sleep 0.8
		$OUT/vptr move 0 0; sleep 0.8; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$2.nw; $OUT/vptr move 900 500; sleep 0.3; wtype -k Escape; sleep 0.5
		$OUT/vptr move 1919 0; sleep 0.8; grim $T/$2-ne.png; $OUT/vptr move 900 500; wtype -k Escape; sleep 0.3
		$OUT/vptr move 1919 1079; sleep 0.8; grim $T/$2-se.png; $OUT/vptr move 900 500; wtype -k Escape; sleep 0.3
		$OUT/vptr move 0 1079; sleep 0.8; grim $T/$2-sw.png
		kill \$PANORAMA_PID" > "$T/$2.log" 2>&1
}
run panorama p
run win95 w
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ "$(grep -o 'corner [a-z ]*' "$T/p.log" | tr '\n' ',')" = "corner top left,corner top right,corner bottom right,corner bottom left," ] &&
	ok "corners: the four fire in turn; the quick pass through top right did not" || no "corners fired: $(grep -o 'corner [a-z ]*' "$T/p.log" | tr '\n' ',')"
python3 - "$T" <<'PY' || fail=1
import sys
from PIL import Image
T = sys.argv[1]
def differs(a, b, box):
    A = Image.open(a).convert("RGB").crop(box); B = Image.open(b).convert("RGB").crop(box)
    a, b = A.tobytes(), B.tobytes()
    return sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
# the power popup at the top right, the calendar at the bottom right: drawn in the panorama run, not in win95's
ne = differs(T + "/p-ne.png", T + "/w-ne.png", (1650, 10, 1910, 200))
print(("ok   corners: something opens at the top right (%d px)" if ne > 2000 else "FAIL top right: %d px") % ne)
sys.exit(0 if ne > 2000 else 1)
PY
[ -n "$KEEP" ] && cp "$T"/*.png "$KEEP"
[ "$(grep -c 'corner ' "$T/w.log")" = 0 ] && ok "corners: off in win95" || no "win95 corners fired"
exit $fail
