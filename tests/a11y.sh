#!/bin/sh
# Accessibility (feature-accessibility): with a screen reader, Panorama's
# notices and the search selection are spoken (PANORAMA_A11Y_SAY: to a
# file here, no voice); GNOME's high contrast on and no theme chosen: the
# contrast theme; a chosen theme wins.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
mkdir -p "$T/bin"
printf '#!/bin/sh\ncase "$*" in *high-contrast) echo true ;; esac\n' > "$T/bin/gsettings"; chmod +x "$T/bin/gsettings"
run() {   # config, env, script
	rm -rf "$T/cfg"; mkdir -p "$T/cfg/panorama"; printf '%s\n' "$1" > "$T/cfg/panorama/config"
	env $2 PATH="$T/bin:$PATH" PANORAMA_NO_GNOME_KEYBOARD=1 XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
	timeout 25 "$OUT/panorama" -s "$3; kill \$PANORAMA_PID" > "$T/log" 2>&1
}
run "" "PANORAMA_A11Y_SAY=$T/said" "sleep 1; wtype -M alt -M shift -k space -m shift -m alt; sleep 0.5
	wtype -M alt -k space -m alt; sleep 0.5; wtype term; sleep 0.8; wtype -k Down; sleep 0.5; wtype -k Escape; sleep 0.3"
grep -q '^One keyboard layout' "$T/said" && ok "a notice is spoken" || no "notice not spoken: $(cat "$T/said" 2>/dev/null)"
[ "$(wc -l < "$T/said")" -ge 2 ] && ok "the search selection is spoken ($(sed -n 2p "$T/said"))" || no "search not spoken: $(cat "$T/said")"
grep -q "high contrast is on: contrast" "$T/log" && ok "GNOME's high contrast, no theme chosen: the contrast theme" || no "no contrast: $(grep -i theme "$T/log" | head -3)"
run "theme = win95" "" "sleep 1"
grep -q "high contrast is on" "$T/log" && no "a chosen theme was overridden" || ok "a chosen theme wins over GNOME's high contrast"
exit $fail
