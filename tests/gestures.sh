#!/bin/sh
# Touchpad gestures (feature-touchpad-gestures): the pointer-gestures
# global is offered, so apps get pinches and swipes. The gestures
# themselves need a touchpad; headless has none (see the ticket).
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
cc "$ROOT/tests/globals.c" $(pkg-config --cflags --libs wayland-client) -o "$T/globals" || { echo "FAIL gestures: build"; exit 1; }
XDG_CONFIG_HOME="$T/cfg" WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 20 "$OUT/panorama" -s "sleep 1; $T/globals > $T/g; kill \$PANORAMA_PID" > "$T/log" 2>&1
grep -q '^zwp_pointer_gestures_v1 ' "$T/g" && echo "ok   gestures: zwp_pointer_gestures_v1 offered" || { echo "FAIL gestures: not offered ($(wc -l < "$T/g") globals)"; exit 1; }
