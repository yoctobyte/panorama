#!/bin/sh
# Run Panorama headless with a script of client commands, then stop it.
# Screenshots: grim shots/NAME.png (relative to work/).
# Keys go in with wtype; the modifier is Alt here: wtype -M alt -k g -m alt
# Example: tools/headless-test.sh 'foot & sleep 1; wtype -M alt -k g -m alt; sleep 1; grim shots/free.png'
ROOT=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$ROOT/work/shots"
mkdir -p "$ROOT/work/test-config"
# tests never touch the real settings
cd "$ROOT/work" && XDG_CONFIG_HOME="$ROOT/work/test-config" PANORAMA_MOD=alt WLR_BACKENDS=headless timeout "${TIMEOUT:-30}" \
	"$ROOT/work/build/ref/panorama" -s "$1; kill \$PANORAMA_PID" 2>&1 | grep -E "ERROR|\[src/" || true
