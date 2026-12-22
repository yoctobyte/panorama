#!/bin/sh
# Panorama's own apps (IDEAS 86, 98) and the terminal font (99):
#  - a notification brings panorama-notify up as a tile, without the focus
#  - MOD+N brings it to the front; x dismisses one, "Clear all" the rest,
#    and the app (started for them) leaves
#  - MOD+H brings the help app to the front, again closes it
#  - a bare "foot" starts at the larger font
# On a private session bus: the desktop's own bus keeps its notifications.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}
command -v notify-send >/dev/null && command -v dbus-run-session >/dev/null || { echo "skip apps.sh: no notify-send / dbus-run-session"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
unset DBUS_SESSION_BUS_ADDRESS
st() { echo "echo get all notes | nc -U -q1 \$PANORAMA_STATE > $T/\$1"; }
timeout 60 dbus-run-session -- "$BIN" -s "
	s() { echo get all notes | nc -U -q1 \$PANORAMA_STATE > $T/\$1; }
	foot & sleep 2
	notify-send -u critical -a demo 'Disk almost full' 'Only 2 GB left'; notify-send -a mail 'New mail' 'From: a teammate'
	sleep 2.5; s a
	wtype -M alt n -m alt; sleep 1.5; s b
	wlrctl pointer move -5000 -5000; wlrctl pointer move 1346 206; sleep 0.3; wlrctl pointer click left; sleep 1; s c
	wlrctl pointer move -5000 -5000; wlrctl pointer move 1308 76; sleep 0.3; wlrctl pointer click left; sleep 1.5; s d
	wtype -M alt h -m alt; sleep 1.5; s e
	wtype -M alt h -m alt; sleep 1; s f
	wtype -M alt t -m alt; sleep 1.5
	ps -o args= -C foot > $T/foot
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q 'app=foot .*state=front focus=1' "$T/a" && grep -q 'app=panorama-notify .*state=tile focus=0' "$T/a" &&
	[ "$(grep -c '^note' "$T/a")" = 2 ] && ok "a notification: the app comes up as a tile, the focus stays" || no "notify arrives: $(grep -o 'app=[^ ]* .*focus=[01]' "$T/a" | sed 's/pid.*state/state/' | tr '\n' ';')"
grep -q 'app=panorama-notify .*state=front focus=1' "$T/b" && ok "MOD+N: notifications to the front" || no "MOD+N"
[ "$(grep -c '^note' "$T/c")" = 1 ] && grep -q 'Disk almost full' "$T/c" && ok "x dismisses one" || no "dismiss: $(grep -c '^note' "$T/c") left"
[ "$(grep -c '^note' "$T/d")" = 0 ] && ! grep -q 'app=panorama-notify' "$T/d" && ok "Clear all: none left, the app leaves" || no "clear: $(grep -c '^note' "$T/d") notes; $(grep -o 'app=panorama-notify' "$T/d")"
grep -q 'app=panorama-help .*state=front focus=1' "$T/e" && ok "MOD+H: help to the front" || no "MOD+H"
! grep -q 'app=panorama-help' "$T/f" && ok "MOD+H again: help closes" || no "MOD+H again"
grep -q 'size=14' "$T/foot" && ok "foot starts at the larger font" || no "foot font: $(cat "$T/foot")"
exit $fail
