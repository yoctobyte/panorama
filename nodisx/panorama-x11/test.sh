#!/bin/sh
# test.sh: build panorama-x11 from its recipe as the target would (onsite.sh,
# pxx only, from $NODISX_WORK/dl) and run Panorama's X11 test on it
# (tests/x11wm.sh: Xvfb, xterm, xdotool): the grid, click to front, Super+Q,
# a second WM refused, Super+Shift+E. PASS: every check ok.
#
#   NODISX_WORK=/data/tmp/nodisx PXX=pxx nodisx/panorama-x11/test.sh   (after record.sh)
set -eu
T=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$T/../.." && pwd)
W=${NODISX_WORK:?set NODISX_WORK to a work directory}
W=$(cd "$W" && pwd -P)
R=$W/recipe/panorama-x11
[ -f "$R/units" ] || { echo "test: no recipe: run record.sh first" >&2; exit 1; }
O=$W/px11-onsite
rm -rf "$O"
DL=$W/dl PXX=${PXX:-pxx} JOBS=${JOBS:-3} sh "$R/onsite.sh" "$O/work" "$O/dest"
out=$(PANORAMA_BIN=$O/work/panorama sh "$ROOT/tests/x11wm.sh")
echo "$out"
echo "$out" | grep -q '^skip' && { echo "test: SKIP"; exit 0; }
n=$(echo "$out" | grep -c '^ok')
echo "$out" | grep -q '^FAIL' && { echo "test: FAIL"; exit 1; }
[ "$n" -ge 5 ] || { echo "test: FAIL ($n checks)"; exit 1; }
echo "test: PASS (pxx build, $n checks)"
