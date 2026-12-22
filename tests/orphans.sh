#!/bin/sh
# Nothing Panorama started outlives it (poke 2026-12-04: tests had left
# nested Panoramas running): when it ends, its apps' scopes stop. A
# startup script leaves a "sleep" behind; after Panorama ends it is gone.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
systemctl --user is-system-running >/dev/null 2>&1 || [ $? -le 1 ] || { echo "skip orphans.sh: no user manager"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
TAG=orphan-$$-$(date +%s)
XDG_CONFIG_HOME="$T/cfg" WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 20 "$OUT/panorama" -s "sh -c 'exec -a $TAG sleep 300' & sleep 1; kill \$PANORAMA_PID; sleep 300" > "$T/log" 2>&1
i=0; while pgrep -f "$TAG" >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
if pgrep -f "$TAG" >/dev/null; then
	echo "FAIL a process started by Panorama outlived it"; pkill -f "$TAG"
	for u in $(systemctl --user list-units --no-legend --plain 'panorama-app-*' | awk '{print $1}'); do   # this test's scope too
		systemctl --user show -p Description --value "$u" | grep -q "$TAG" && systemctl --user stop "$u"
	done
	exit 1
fi
grep -q 'scopes stop' "$T/log" && echo "ok   when Panorama ends, what it started ends too" || { echo "FAIL no scope stop in the log (scopes: $(grep 'systemd scopes' "$T/log"))"; exit 1; }

# runtime files: those of ended Panoramas are swept at start, a live
# process's stay; a terminal from MOD+T, closed, leaves no status file
R=$T/run; mkdir -p "$R"; chmod 700 "$R"
sh -c 'exit 0' & DEAD=$!; wait $DEAD
sleep 300 & LIVE=$!
touch "$R/panorama-$DEAD.state" "$R/panorama-clock-$DEAD" "$R/panorama-term-$DEAD-3" "$R/panorama-clock-$LIVE" "$R/panorama-icons"
command -v foot >/dev/null && TERMKEYS="wtype -M alt -k t -m alt; sleep 2; wtype -M alt -k q -m alt; sleep 1.5; ls $R > $T/after;"
XDG_RUNTIME_DIR=$R XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 30 "$OUT/panorama" -s "sleep 1; $TERMKEYS kill \$PANORAMA_PID" > "$T/log2" 2>&1
kill $LIVE
left=$(ls "$R" | grep -c "$DEAD")
[ "$left" = 0 ] && [ -e "$R/panorama-clock-$LIVE" ] && [ -e "$R/panorama-icons" ] && echo "ok   stale runtime files swept at start, live ones kept" || { echo "FAIL sweep: $(ls "$R" | tr '\n' ' ')"; exit 1; }
if [ -n "$TERMKEYS" ]; then
	grep -q 'panorama-term-' "$T/after" && { echo "FAIL a closed terminal left $(grep panorama-term- "$T/after")"; exit 1; } || echo "ok   a terminal opened and closed leaves no status file"
fi
