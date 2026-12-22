#!/bin/sh
# Nested on a scaled host (feature-nested-host-scale): a Panorama plays a
# 200% host (PANORAMA_CLIENT_SCALE=2, tests only); a Panorama nested in it
# follows the host's preferred buffer scale (our wlroots patch,
# deps/patches) and gets an output of the window's real pixel size.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/a" "$T/b"
PANORAMA_CLIENT_SCALE=2 XDG_CONFIG_HOME="$T/a" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 30 "$OUT/panorama" -s "
	XDG_CONFIG_HOME=$T/b WLR_BACKENDS=wayland WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 PANORAMA_SIZE=800x600 $OUT/panorama > $T/inner.log 2>&1 &
	sleep 4; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/outer
	kill \$PANORAMA_PID" > "$T/outer.log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
i=0; while ! grep -q 'host window is gone: ending' "$T/inner.log" && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
grep -q 'host window is gone: ending' "$T/inner.log" && ok "nested: when the host goes, the nested Panorama ends too" || no "the nested Panorama outlived its host: $(tail -2 "$T/inner.log")"
i=0; while ! grep -q 'Panorama ends' "$T/inner.log" && [ $i -lt 30 ]; do sleep 0.1; i=$((i + 1)); done
grep -q 'Panorama ends' "$T/inner.log" && ! grep -q 'Assertion' "$T/inner.log" && ok "nested: it ends cleanly (no wlroots assertion on the lost backend)" || no "unclean end: $(grep -E 'Assertion|ends' "$T/inner.log" | head -2)"
grep -q 'Host surface scale 2' "$T/inner.log" && ok "nested: the host's buffer scale (2) reaches the nested Panorama" || no "no scale event: $(grep -i 'output' "$T/inner.log" | head -3)"
# the host gives the window its canvas, 1920x1080: the nested screen is 4K
grep -q 'now 3840x2160' "$T/inner.log" && grep -q 'buffer=3840x2160' "$T/outer" && ok "nested: an output of the window's real pixels (3840x2160 for 1920x1080 at 200%)" || no "sizes: $(grep 'host asks' "$T/inner.log" | tail -1) / $(grep -o 'buffer=[0-9x]*' "$T/outer")"
# apps draw sharp (feature-fractional-scale): on a 4K screen the canvas is
# 1920x1080 and the app is told scale 2, so its buffer is the screen's
# pixels; PANORAMA_APP_SCALE=canvas keeps scale 1
if command -v foot >/dev/null; then
	for mode in full canvas; do
		mkdir -p "$T/c-$mode"
		PANORAMA_APP_SCALE=$mode PANORAMA_SIZE=3840x2160 XDG_CONFIG_HOME="$T/c-$mode" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
		timeout 30 "$OUT/panorama" -s "foot & sleep 3; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/s-$mode; kill \$PANORAMA_PID" > "$T/l-$mode" 2>&1
	done
	grep -q 'app=foot .*buffer=3840x' "$T/s-full" && grep -q 'app=foot .*buffer=1920x' "$T/s-canvas" &&
		ok "4K: apps draw at the screen's pixels (scale 2 on the 1920x1080 canvas); canvas mode: scale 1" ||
		no "4K buffers: $(grep -o 'buffer=[0-9x]*' "$T/s-full") / $(grep -o 'buffer=[0-9x]*' "$T/s-canvas")"
	# canvas "front" and render "tile": the window draws its block's pixels, 1:1 (not twice them)
	for m in front tile; do
		mkdir -p "$T/k-$m/panorama"
		[ $m = front ] && echo 'canvas = front' > "$T/k-$m/panorama/config" || echo 'render = tile' > "$T/k-$m/panorama/config"
		PANORAMA_SIZE=3840x2160 XDG_CONFIG_HOME="$T/k-$m" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
		timeout 30 "$OUT/panorama" -s "foot & sleep 1; foot & sleep 3; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/k-$m.st; kill \$PANORAMA_PID" > "$T/k-$m.log" 2>&1
		line=$(grep '^win .*state=front' "$T/k-$m.st")
		tw=$(echo "$line" | sed -n 's/.* tile=\([0-9]*\)x.*/\1/p'); bw=$(echo "$line" | sed -n 's/.* buffer=\([0-9]*\)x.*/\1/p')
		[ -n "$tw" ] && [ "$tw" = "$bw" ] && ok "4K, $m: the front window's buffer is its block ($bw px wide)" || no "4K $m: tile $tw, buffer $bw"
	done
fi
exit $fail
