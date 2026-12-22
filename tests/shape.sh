#!/bin/sh
# Text beyond Latin (feature-harfbuzz): shape.c with a real Latin-only main
# font (Noto Sans, the themes' usual), fallback fonts and harfbuzz.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
F=${PANORAMA_TEST_FONT:-/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf}
[ -f "$F" ] || { echo "skip shape.sh: no $F"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
if pkg-config --exists harfbuzz; then HB="-DHAVE_HARFBUZZ $(pkg-config --cflags --libs harfbuzz)"; else HB=""; fi
cc -std=c11 -O1 -o "$T/t" "$ROOT/tests/shape_test.c" "$ROOT/src/shape.c" "$ROOT/src/fontpath.c" $(pkg-config --cflags --libs freetype2) $HB || { echo "FAIL shape: build"; exit 1; }
"$T/t" "$F"
