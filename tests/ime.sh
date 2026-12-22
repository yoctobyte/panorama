#!/bin/sh
# Input methods (text-input-v3 + input-method-v2): a test input method
# commits a line, and foot (a text-input-v3 client) types it into its shell.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
command -v foot >/dev/null || { echo "skip ime: no foot"; exit 0; }
X=$(ls "$ROOT"/work/src/wlroots-*/protocol/input-method-unstable-v2.xml 2>/dev/null | head -1)
[ -f "$X" ] || { echo "skip ime: no input-method-unstable-v2.xml"; exit 0; }
wayland-scanner client-header "$X" "$T/input-method-unstable-v2-client-protocol.h" &&
wayland-scanner private-code "$X" "$T/im.c" &&
cc -I"$T" "$ROOT/tests/ime_client.c" "$T/im.c" $(pkg-config --cflags --libs wayland-client) -o "$T/ime" || { echo "FAIL ime: test client did not build"; exit 1; }
export XDG_CONFIG_HOME="$ROOT/work/test-config" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
timeout 30 "$BIN" -s "
	$T/ime 'typed by the input method
' 5 > $T/ime.log 2>&1 &
	sleep 0.5
	foot sh -c 'read x; echo \"\$x\" > $T/got; sleep 1' & sleep 3.5; grim $T/popup.png; sleep 4
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
grep -q 'ime: committed' "$T/ime.log" && [ "$(cat "$T/got" 2>/dev/null)" = "typed by the input method" ] &&
	echo "ok   input method: activated by foot's text field, its text reaches the app" ||
	{ echo "FAIL input method: $(cat "$T/ime.log" "$T/got" 2>/dev/null | tr '\n' ' ')"; fail=1; }
# the candidate popup: drawn by Panorama, near the text cursor
if command -v python3 >/dev/null && python3 -c 'import PIL' 2>/dev/null; then
	n=$(python3 -c "from PIL import Image; im=Image.open('$T/popup.png').convert('RGB'); px=im.load(); print(sum(1 for y in range(im.height) for x in range(im.width) if px[x,y]==(255,0,255)))")
	[ "$n" -gt 1000 ] && echo "ok   input method popup drawn with the text field's window ($n magenta pixels)" ||
		{ echo "FAIL input method popup: $n magenta pixels; $(grep popup "$T/ime.log" | tr '\n' ' ')"; fail=1; }
fi
exit $fail
