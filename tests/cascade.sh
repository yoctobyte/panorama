#!/bin/sh
# Free layout (win95): new windows cascade, none lands on another's spot
# (each came in its own arrange and all got the first place, the top one
# hiding the rest). Three foot windows, one after the other.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
XDG_CONFIG_HOME=$T/cfg PANORAMA_THEME=win95 PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman \
PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 30 "$OUT/panorama" -s "foot & sleep 1; foot & sleep 1; foot & sleep 2
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/st; kill \$PANORAMA_PID" > "$T/log" 2>&1
n=$(grep -c '^win .*app=foot' "$T/st"); spots=$(grep '^win .*app=foot' "$T/st" | grep -o ' at=[0-9,]*' | sort -u | wc -l)
grep -q 'mode=free' "$T/st" && [ "$n" = 3 ] && [ "$spots" = 3 ] && { echo "ok   free layout: three new windows, three places"; exit 0; }
echo "FAIL free layout: $n windows on $spots places ($(grep -o 'mode=[a-z]*' "$T/st" | head -1))"; exit 1
