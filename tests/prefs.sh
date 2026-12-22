#!/bin/sh
# App size and place (IDEAS 17, 21), free layout: an app moved, closed and
# opened again comes back where it was, as big; the memory is a file next
# to the settings.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${PANORAMA_OUT:-$ROOT/work/build/ref}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg/panorama"; echo 'layout = free' > "$T/cfg/panorama/config"
export XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
timeout 60 "$OUT/panorama" -s "
	s() { echo get all | nc -U -q1 \$PANORAMA_STATE > $T/\$1; }
	foot -a pt1 & P=\$!; sleep 1.5; s a
	wtype -M alt -s 2000 -m alt & sleep 0.3
	$OUT/vptr move 634 356 down move 650 370 sleep 150 move 800 450 sleep 150 move 934 506 sleep 300 up; sleep 1.2; s b
	kill \$P; sleep 1; s gone
	foot -a pt1 & sleep 1.5; s c
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
at() { grep '^win .*app=pt1 ' "$T/$1" | grep -o 'tile=[^ ]*\|at=[^ ]*' | tr '\n' ' '; }
a=$(at a); b=$(at b); c=$(at c)
[ -n "$b" ] && [ "$a" != "$b" ] && ok "moved by MOD+drag ($a-> $b)" || no "drag: $a -> $b"
grep -q '^pt1	0	' "$T/cfg/panorama/apps" && ok "learnt in panorama/apps" || no "apps file: $(cat "$T/cfg/panorama/apps" 2>&1)"
! grep -q 'app=pt1' "$T/gone" && [ "$b" = "$c" ] && ok "opened again: same place and size ($c)" || no "reopen: $b vs $c"
exit $fail
