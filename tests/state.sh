#!/bin/sh
# The grid state API (IDEAS 89): a watcher sees apps come, take the front
# and go; "get self" from a shell in a terminal sees that terminal only.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export XDG_CONFIG_HOME="$ROOT/work/test-config" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
timeout 30 "$BIN" -s "
	while [ ! -S \$PANORAMA_STATE ]; do sleep 0.1; done
	( echo 'watch all'; sleep 5 ) | nc -U \$PANORAMA_STATE > $T/watch &
	sleep 0.5; foot -T a & sleep 1
	foot sh -c 'sleep 1; echo get self | nc -U -q1 \$PANORAMA_STATE > $T/self; sleep 1' & sleep 3
	kill %2 2>/dev/null; sleep 1.5
	kill \$PANORAMA_PID" >"$T/log" 2>&1
fail=0
check() { if grep -qE "$2" "$T/$1"; then echo "ok   $3"; else echo "FAIL $3"; fail=1; fi; }
check watch '^layout screen=.* mode=auto' 'layout line (auto by default)'
check watch '^win id=1 .*state=front' 'one app alone is in front'
check watch '^win id=2 .*state=front' 'a new app takes the front'
check watch '^win id=1 .*state=tile' 'the old front steps down to a tile'
check watch '^gone id=' 'a window that goes'
check watch '^win id=1 .*asleep=1 suspended=1' 'a snapshot tile is told it is suspended (xdg-shell 6, IDEAS 89)'
check self '^win id=2 ' 'get self: its own terminal'
if grep -q '^win id=1 ' "$T/self"; then echo "FAIL get self sees another app"; fail=1; fi
exit $fail
