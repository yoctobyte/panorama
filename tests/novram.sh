#!/bin/sh
# Out of GPU memory (TODO: own console when the GPU is out of memory).
# Headless, CPU only; the hooks play the failures (src/main.c).
#   renderer: no GPU renderer        -> draws on the CPU, runs
#   gpu:      no buffer on the GPU   -> starts again on the CPU, runs
#   screen:   no buffer at all       -> ends at once with status 3
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export XDG_CONFIG_HOME="$ROOT/work/test-config" PANORAMA_MOD=alt WLR_BACKENDS=headless PANORAMA_NO_CLOCK=1
fail=0
run() {   # hook, expected status, log line that must be there
	PANORAMA_TEST_NO_VRAM=$1 timeout 20 "$BIN" -s 'sleep 1; kill $PANORAMA_PID' >"$T/log" 2>&1
	st=$?
	if [ "$st" = "$2" ] && grep -q "$3" "$T/log"; then echo "ok   $1 (status $st)"
	else echo "FAIL $1 (status $st, want $2 and \"$3\")"; tail -5 "$T/log"; fail=1; fi
}
run renderer 0 'Panorama on WAYLAND_DISPLAY'
run gpu 0 'starting again on the CPU'
WLR_RENDERER=pixman run screen 3 'no screen could be lit'
exit $fail
