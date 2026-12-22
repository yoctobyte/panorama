#!/bin/sh
# Win32 windows from NNT (feature-nnt-windows), with xterm as the stand-in
# (WM_CLASS nnt/NNT) and xdotool for what Win32 asks of the X server: a
# window is where it asked to be, 1:1, above the grid; it moves when it
# asks; a click focuses and raises it; a raise request raises it; keys go
# to it. The pointer comes through the state socket (PANORAMA_TEST_POINTER).
# Keys by xdotool (to the X focus): wtype's own keymap per key comes out
# garbled in Xwayland, NNT or not.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
for t in xterm xdotool Xwayland foot; do command -v $t >/dev/null || { echo "skip nnt.sh: no $t"; exit 0; }; done
T=$(mktemp -d); trap '[ -n "$KEEP" ] || rm -rf "$T"' EXIT; [ -n "$KEEP" ] && echo "keeping $T"
mkdir -p "$T/cfg"
cc -O1 -o "$T/xstate" "$ROOT/tests/tools/xstate.c" -lxcb 2>/dev/null && cc -O1 -o "$T/xpopup" "$ROOT/tests/tools/xpopup.c" -lxcb 2>/dev/null || { echo "skip nnt.sh: cannot build tests/tools/xstate.c (libxcb-dev)"; exit 0; }
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
st() { echo "echo get all | nc -U -q1 \$PANORAMA_STATE > $T/$1"; }
ptr() { echo "printf 'pointer $*\\n' | nc -U -q1 \$PANORAMA_STATE >/dev/null"; }
f() { grep "^win .*title=$2\( \|\$\)" "$T/$1" | grep -o " $3=[^ ]*" | head -1 | cut -d= -f2; }
XDG_CONFIG_HOME="$T/cfg" PANORAMA_TEST_POINTER=1 PANORAMA_MOD=alt PANORAMA_SIZE=1280x800 \
WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 100 "$OUT/panorama" -s "foot --app-id=G & sleep 1.5; foot --app-id=H & sleep 1.5; $(st g0)
	xterm -name nnt -class NNT -T One -geometry 40x10+100+150 -e sh & sleep 2.5
	xterm -name xterm -class NOT -T Two -geometry 40x10+300+250 -e sh & sleep 2.5; $(st s0)
	xdotool search --name '^One\$' windowmove 500 400; sleep 1; $(st s1)
	$(ptr move 520 420); $(ptr down 1); $(ptr move 1000 700); sleep 0.3
	xdotool getmouselocation --shell > $T/held; $(ptr up 1); sleep 0.7; $(st s2)
	xdotool search --name '^Two\$' windowraise; sleep 1; $(st s3)
	$(ptr move 320 270); $(ptr down 1); $(ptr up 1); sleep 0.5
	xdotool type '  touch $T/typed'; xdotool key Return; sleep 1; $(st s4)
	$(ptr warp 340 300); sleep 0.3; xdotool getmouselocation --shell > $T/warp
	xdotool search --name '^Two\$' windowminimize; sleep 0.7; $(st m1)
	xdotool search --name '^Two\$' windowactivate; sleep 0.7; $(st m2)
	wtype -M alt -k Tab -m alt; sleep 0.8; $(st ov); wtype -M alt -k Tab -m alt; sleep 0.5
	$T/xpopup 900 120 160 200 3 \$(xdotool search --name '^One\$') & sleep 1.5; grim $T/menu.png; sleep 2
	$T/xstate \$(xdotool search --name '^One\$') add ABOVE; sleep 0.5
	xdotool search --name '^Two\$' windowraise; sleep 0.7; $(st s5)
	kill \$PANORAMA_PID" > "$T/log" 2>&1
[ "$(f s0 One geom)" = "100,150,$(f s0 One geom | cut -d, -f3)" ] && [ "$(f s0 One at)" = "100,150" ] \
	&& ok "placed where it asked (100,150), drawn there 1:1 ($(f s0 One tile))" || no "place: geom=$(f s0 One geom) at=$(f s0 One at) tile=$(f s0 One tile)"
[ "$(f s0 One tile)" = "$(f s0 One geom | cut -d, -f3)" ] || no "not 1:1: tile=$(f s0 One tile) geom=$(f s0 One geom)"
[ "$(f s0 Two stack)" -gt "$(f s0 One stack)" ] 2>/dev/null && ok "the newer window is above" || no "stack: One $(f s0 One stack) Two $(f s0 Two stack)"
ha() { grep "^win .*app=H " "$T/$1" | grep -o ' area=[0-9]*' | cut -d= -f2; }
[ -n "$(ha g0)" ] && [ "$(ha s0)" = "$(ha g0)" ] && ok "the grid goes on as before (its main window keeps its size, $(ha s0)%)" || no "grid: H area $(ha g0)% before, $(ha s0)% with NNT windows"
[ "$(f s1 One at)" = "500,400" ] && ok "moved when it asked (500,400)" || no "move: at=$(f s1 One at) geom=$(f s1 One geom)"
[ "$(f s2 One focus)" = 1 ] && [ "$(f s2 One stack)" -gt "$(f s2 Two stack)" ] 2>/dev/null \
	&& ok "a click focuses and raises it" || no "click: focus=$(f s2 One focus) stack One $(f s2 One stack) Two $(f s2 Two stack)"
[ "$(f s3 Two stack)" -gt "$(f s3 One stack)" ] 2>/dev/null && ok "a raise request raises it" || no "raise: One $(f s3 One stack) Two $(f s3 Two stack)"
[ -e "$T/typed" ] && [ "$(f s4 Two focus)" = 1 ] && ok "keys go to the clicked window" || no "keys: typed=$([ -e "$T/typed" ] && echo yes || echo no) focus Two=$(f s4 Two focus)"
[ "$(grep '^X=' "$T/held" | cut -d= -f2),$(grep '^Y=' "$T/held" | cut -d= -f2)" = "1000,700" ] \
	&& ok "button held, pointer outside the window: X sees 1000,700 (GetCursorPos)" || no "held pointer: $(tr '\n' ' ' < "$T/held")"
[ "$(f s5 One topmost)" = 1 ] && [ "$(f s5 One stack)" -lt "$(f s5 Two stack)" ] 2>/dev/null \
	&& [ "$(grep -n 'title=One ' "$T/s5" | cut -d: -f1)" ] && ok "topmost (_NET_WM_STATE_ABOVE) stays above a window raised later" \
	|| no "topmost: One topmost=$(f s5 One topmost) stack=$(f s5 One stack), Two stack=$(f s5 Two stack)"
[ "$(grep '^X=' "$T/warp" | cut -d= -f2),$(grep '^Y=' "$T/warp" | cut -d= -f2)" = "340,300" ] \
	&& ok "pointer warp (SetCursorPos) moves the pointer; X sees 340,300" || no "warp: $(tr '\n' ' ' < "$T/warp")"
# a menu (override redirect) far outside its owner One (500,400): drawn where it asked, red
px=$(python3 -I -c "
import sys, zlib, struct
d = open(sys.argv[1], 'rb').read(); i = 8; w = h = 0; raw = b''
while i < len(d):
    n, t = struct.unpack('>I4s', d[i:i+8]); c = d[i+8:i+8+n]; i += 12 + n
    if t == b'IHDR': w, h, bd, ct = struct.unpack('>IIBB', c[:10])
    if t == b'IDAT': raw += c
raw = zlib.decompress(raw); bpp = 4 if ct == 6 else 3; st = w * bpp + 1
prev = bytearray(st - 1); rows = []
for y in range(h):
    f = raw[y*st]; line = bytearray(raw[y*st+1:(y+1)*st])
    for x in range(len(line)):
        a = line[x-bpp] if x >= bpp else 0; b = prev[x]; cc = prev[x-bpp] if x >= bpp else 0
        if f == 1: line[x] = (line[x] + a) & 255
        elif f == 2: line[x] = (line[x] + b) & 255
        elif f == 3: line[x] = (line[x] + (a + b) // 2) & 255
        elif f == 4:
            p = a + b - cc; pa, pb, pc = abs(p - a), abs(p - b), abs(p - cc)
            line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else cc)) & 255
    rows.append(line); prev = line
for x, y in ((980, 220), (905, 125), (1055, 315)):
    print('%d,%d,%d' % tuple(rows[y][x*bpp:x*bpp+3]), end=' ')
" "$T/menu.png" 2>&1)
[ "$px" = "255,0,0 255,0,0 255,0,0 " ] && ok "a menu (override redirect) outside its owner: drawn where it asked" || no "menu pixels at 980,220 905,125 1055,315: $px"
# the work area (_NET_WORKAREA, Win32's SPI_GETWORKAREA): the screen less a theme's taskbar
mkdir -p "$T/cfg2"
PANORAMA_THEME=win95 XDG_CONFIG_HOME="$T/cfg2" PANORAMA_MOD=alt PANORAMA_SIZE=1280x800 WLR_BACKENDS=headless \
WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 timeout 20 "$OUT/panorama" -s "xterm -name nnt -class NNT -e sh & sleep 3
	xprop -root _NET_WORKAREA > $T/wa; kill \$PANORAMA_PID" > "$T/log2" 2>&1
wa=$(grep -o '= .*' "$T/wa" | tr -d '= ')
case "$wa" in 0,0,1280,7[0-9][0-9]) ok "work area for maximize: $wa (win95's taskbar left out)" ;; *) no "work area: '$wa'" ;; esac
# two screens: the one an NNT window is on goes, the window comes onto the
# other (inside it); the screen returns, the window goes back where it was
mkdir -p "$T/cfg3"
XDG_CONFIG_HOME="$T/cfg3" WLR_HEADLESS_OUTPUTS=2 PANORAMA_TEST_HOTPLUG=1 PANORAMA_TEST_POINTER=1 PANORAMA_MOD=alt \
PANORAMA_SIZE=1280x800 WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 40 "$OUT/panorama" -s "xterm -name nnt -class NNT -T Far -geometry 40x10+1380+100 -e sh & sleep 3
	$(ptr move 1400 120); $(ptr down 1); $(ptr up 1); sleep 0.5; $(st h0)
	kill -35 \$PANORAMA_PID; sleep 1; $(st h1)
	kill -35 \$PANORAMA_PID; sleep 1.5; $(st h2)
	kill \$PANORAMA_PID" > "$T/log3" 2>&1
g0=$(f h0 Far geom); g1=$(f h1 Far geom); g2=$(f h2 Far geom)
x1=$(echo "$g1" | cut -d, -f1); y1=$(echo "$g1" | cut -d, -f2); w1=$(echo "$g1" | cut -d, -f3 | cut -dx -f1)
[ "$g0" ] && [ "$x1" ] && [ "$x1" -ge 0 ] && [ $((x1 + w1)) -le 1280 ] && [ "$y1" -ge 0 ] \
	&& ok "its screen unplugged: the NNT window comes onto the other ($g0 -> $g1)" || no "unplug: $g0 -> $g1 ($(grep 'test:' "$T/log3" | head -2 | tr '\n' ' '))"
[ "$g0" ] && [ "$g2" = "$g0" ] && ok "the screen back: the window back where it was ($g2)" || no "replug: $g2 (was $g0)"
[ "$(f m1 Two min)" = 1 ] && [ "$(f m1 Two tile)" = 0x0 ] && [ "$(f m2 Two min)" = 0 ] && [ "$(f m2 Two focus)" = 1 ] \
	&& ok "minimized by the app: hidden; activated: back, focused" || no "minimize: m1 min=$(f m1 Two min) tile=$(f m1 Two tile); m2 min=$(f m2 Two min) focus=$(f m2 Two focus)"
[ "$(f ov One tile)" = 0x0 ] && [ "$(f ov Two tile)" = 0x0 ] && ok "the overview shows the grid, NNT's windows out of the way" || no "overview: One tile=$(f ov One tile) Two tile=$(f ov Two tile)"
grep -q "nnt=1" "$T/s0" && ok "state: class, owner, geom, title, stack" || no "state: $(grep '^win .*x11=' "$T/s0" | head -1 | cut -c1-200)"
exit $fail
