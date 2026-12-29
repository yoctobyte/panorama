#!/bin/sh
# The overview by keyboard: MOD+Tab opens it, Escape leaves it (as on
# GNOME); MOD+O there sends the window to the other screen and leaves the
# overview, so no empty place stays behind. Two headless screens, foot.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
st() { echo "sleep 0.5; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$1"; }
XDG_CONFIG_HOME=$T/cfg WLR_HEADLESS_OUTPUTS=2 PANORAMA_MOD=alt PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman \
PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 40 "$OUT/panorama" -s "foot & foot & sleep 3
	wtype -M alt -k Tab -m alt; $(st open)
	wtype -k Escape; $(st esc)
	wtype -M alt -k Tab -m alt; sleep 0.5; wtype -M alt -k o -m alt; $(st moved)
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q 'scene=Overview' "$T/open" && ok "MOD+Tab: the overview" || no "no overview: $(grep '^layout' "$T/open" | head -2)"
[ -s "$T/esc" ] && ! grep -q 'scene=Overview' "$T/esc" && ok "Escape leaves it" || no "still in the overview after Escape"
s1=$(grep '^layout' "$T/moved" | head -1 | grep -o 'screen=[^ ]*'); n=$(grep -c "^win .*app=foot" "$T/moved")
others=$(grep "^win .*app=foot" "$T/moved" | grep -vc "$s1")
! grep -q 'scene=Overview' "$T/moved" && [ "$n" = 2 ] && [ "$others" = 1 ] &&
	ok "MOD+O in the overview: one foot on the other screen, the overview left" ||
	no "after MOD+O: $(grep -E '^(layout|win)' "$T/moved" | grep -o 'screen=[^ ]*\|scene=[A-Za-z]*' | tr '\n' ' ')"
exit $fail
