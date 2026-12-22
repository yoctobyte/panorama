#!/bin/sh
# Screens coming and going (feature-hotplug-lid), two headless screens.
# Unplugged: the current screen's window goes to the other; plugged again
# (same name), it comes back. Lid (PANORAMA_INTERNAL_OUTPUT plays the
# laptop's own screen): closed with another screen it goes off, its
# windows move; open: it and they come back. Test hooks: signal 35
# (SIGRTMIN+1) unplug/plug, 36 (SIGRTMIN+2) the lid.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip hotplug.sh: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
st() { echo "echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$1"; }
scr() { grep "^win .*app=$2 " "$T/$1" | grep -o 'screen=[A-Z0-9-]*' | cut -d= -f2; }
IN=HEADLESS-1   # where A returns and B opens: the laptop's own screen
XDG_CONFIG_HOME="$T/cfg" WLR_HEADLESS_OUTPUTS=2 PANORAMA_TEST_HOTPLUG=1 PANORAMA_TEST_LID=1 PANORAMA_INTERNAL_OUTPUT=$IN \
PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 40 "$OUT/panorama" -s "foot --app-id=A & sleep 1.5; wtype -M alt -k o -m alt; sleep 0.8; $(st a0)
	kill -35 \$PANORAMA_PID; sleep 1; $(st a1)
	kill -35 \$PANORAMA_PID; sleep 1.5; $(st a2)
	foot --app-id=B & sleep 1.5; wtype -M alt -k o -m alt; sleep 0.8; $(st b0)
	kill -36 \$PANORAMA_PID; sleep 1; $(st b1)
	kill -36 \$PANORAMA_PID; sleep 1.5; $(st b2)
	kill \$PANORAMA_PID" > "$T/log" 2>&1
a0=$(scr a0 A); a1=$(scr a1 A); a2=$(scr a2 A)
[ -n "$a0" ] && [ -n "$a1" ] && [ "$a1" != "$a0" ] && ok "$a0 unplugged: A moves to $a1" || no "unplug: A $a0 -> $a1"
[ -n "$a0" ] && [ "$a2" = "$a0" ] && ok "$a0 plugged again: A back on it" || no "replug: A $a2 (was $a0); $(grep 'test: \|back on it' "$T/log" | tail -3)"
b0=$(scr b0 B); b1=$(scr b1 B); b2=$(scr b2 B)
grep -q "^layout screen=$IN" "$T/b1" && no "lid closed: $IN still on" || ok "lid closed with another screen: the laptop's own ($IN) off"
if [ "$b0" = "$IN" ]; then
	[ "$b1" != "$IN" ] && [ -n "$b1" ] && [ "$b2" = "$IN" ] && ok "B moves off $IN and comes back when the lid opens" || no "lid: B $b0 -> $b1 -> $b2"
else
	[ "$b2" = "$b0" ] && ok "B on the other screen stays put ($b0)" || no "lid: B $b0 -> $b2"
fi
grep -q "^layout screen=$IN" "$T/b2" && ok "lid open: $IN on again" || no "lid open: no $IN ($(grep -c '^layout' "$T/b2") screens)"
grep -q 'Panorama ends\|update: going' "$T/log" && [ "$(grep -c 'Panorama ends' "$T/log")" -gt 1 ] && no "Panorama restarted or ended early"
exit $fail
