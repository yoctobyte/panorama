#!/bin/sh
# Docks (IDEAS 105, 109): win95's taskbar (skin.taskbar: dock south 30)
# takes its room from the windows; its buttons follow the windows; a click
# on the active window's button minimizes it (taskbar_click_active), the
# next brings it back to its place.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null && [ -x "$OUT/vptr" ] || { echo "skip dock.sh: no foot or vptr"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg" "$T/cfg2"
export PANORAMA_THEME=win95 XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
# buttons in opening order after Start: foot (~150), second (~300)
timeout 40 "$OUT/panorama" -s "
	foot & sleep 1.5; foot -T second & sleep 2.5
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/s1
	$OUT/vptr move 300 1065 down up; sleep 1; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/s2
	$OUT/vptr move 300 1065 down up; sleep 1; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/s3
	$OUT/vptr move 150 1065 down up; sleep 1; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/s4
	wtype -P Alt_L -p Alt_L; sleep 0.8; grim $T/tap.png; wtype -k Escape; sleep 0.8; grim $T/esc.png
	$OUT/vptr move 30 1065 down up; sleep 0.8; grim $T/start.png
	$OUT/vptr move 30 1065 down up; sleep 0.8; grim $T/again.png
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
f() { grep "^win id=$2 " "$T/$1" | grep -o "focus=. \|tile=[0-9x]*" | tr -d ' ' | paste -sd' '; }
# full size is the work area: 1080 less the 30 line taskbar, less the frame
grep -q "^win id=1 .*buffer=1918x1027" "$T/s1" && ok "dock: apps are sized for the screen less the taskbar" || no "buffer: $(grep -o 'buffer=[0-9x]*' "$T/s1" | head -1)"
[ "$(f s2 2)" = "focus=0 tile=384x210" ] && [ "$(f s2 1 | cut -d' ' -f1)" = "focus=1" ] && ok "dock: the active window's button minimizes it" || no "after the 1st click: 1: $(f s2 1) / 2: $(f s2 2)"
[ "$(f s3 2)" = "focus=1 tile=960x525" ] && ok "dock: its button again brings it back to its place" || no "after the 2nd click: $(f s3 2)"
[ "$(f s4 1 | cut -d' ' -f1)" = "focus=1" ] && [ "$(f s4 2)" = "focus=0 tile=960x525" ] && ok "dock: another window's button focuses it" || no "after the 3rd click: 1: $(f s4 1) / 2: $(f s4 2)"
# the start menu (skin.start_menu: popup south left): win95 grey over the
# teal desktop, left, just over the taskbar
px() { python3 -c "from PIL import Image; print(Image.open('$1').convert('RGB').getpixel((240, 1030)))"; }
grey="(192, 192, 192)"
[ "$(px "$T/tap.png")" = "$grey" ] && [ "$(px "$T/esc.png")" != "$grey" ] && ok "start menu: the modifier alone opens it (mod_tap), Escape closes it" || no "mod tap: $(px "$T/tap.png") / $(px "$T/esc.png")"
[ "$(px "$T/start.png")" = "$grey" ] && [ "$(px "$T/again.png")" != "$grey" ] && ok "start menu: Start opens and closes it" || no "Start: $(px "$T/start.png") / $(px "$T/again.png")"
# ubuntu: a top bar (32) and a west dock (64); Activities opens and closes
# the overview; a running app's dock button focuses it
PANORAMA_THEME=ubuntu XDG_CONFIG_HOME="$T/cfg2" timeout 40 "$OUT/panorama" -s "
	foot & sleep 1.5; foot -T second & sleep 3; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/u1
	$OUT/vptr move 40 15 down up; sleep 1; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/u2
	$OUT/vptr move 40 15 down up; sleep 1; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/u3
	sleep 3; grim $T/cal0.png; $OUT/vptr move 960 15 down up; sleep 1.5; grim $T/cal1.png
	wtype -k Escape; sleep 0.8; grim $T/cal2.png
	kill \$PANORAMA_PID" > "$T/ulog" 2>&1
clear=1
for at in $(grep -o ' at=[0-9-]*,[0-9-]*' "$T/u1" | cut -d= -f2); do
	[ "${at%,*}" -ge 64 ] && [ "${at#*,}" -ge 32 ] || clear=0
done
[ "$(grep -c '^win' "$T/u1")" = 2 ] && [ $clear = 1 ] && ok "ubuntu: windows keep clear of the top bar and the dock" || no "ubuntu places: $(grep -o ' at=[0-9,-]*' "$T/u1" | tr '\n' ' ')"
grep -q 'scene=Overview' "$T/u2" && ! grep -q 'scene=Overview' "$T/u3" && ok "ubuntu: Activities opens and closes the overview" || no "activities: $(grep -o 'scene=[A-Za-z]*' "$T/u2" "$T/u3" | tr '\n' ' ')"
# win95's desktop icons (behaviour.desktop_icons: files): Home, then the
# desktop folder's files; a double click opens with the "files" opener
mkdir -p "$T/home/Desktop/Projects" "$T/cfg3/panorama"; echo hi > "$T/home/Desktop/notes.txt"
printf '#!/bin/sh\necho "$1" >> %s/opened\n' "$T" > "$T/opener"; chmod +x "$T/opener"
echo "files = $T/opener" > "$T/cfg3/panorama/config"
HOME="$T/home" XDG_CONFIG_HOME="$T/cfg3" timeout 30 "$OUT/panorama" -s "
	sleep 1.5; $OUT/vptr move 50 220 down up; sleep 0.6; $OUT/vptr move 50 130 down up down up; sleep 1
	kill \$PANORAMA_PID" > "$T/dlog" 2>&1
[ "$(cat "$T/opened" 2>/dev/null)" = "$T/home/Desktop/Projects" ] && ok "desktop icons: a double click opens (Projects, the second icon)" || no "opened: $(cat "$T/opened" 2>/dev/null)"
# the calendar (clock_click: calendar) hangs under the top bar's clock;
# Escape closes it (its region: as before it opened, the notifications too)
reg() { python3 -c "from PIL import Image; print(hash(Image.open('$1').convert('RGB').crop((800, 120, 1120, 340)).tobytes()))"; }
[ "$(reg "$T/cal1.png")" != "$(reg "$T/cal2.png")" ] && [ "$(reg "$T/cal0.png")" != "$(reg "$T/cal1.png")" ] &&
	ok "ubuntu: a click on the clock opens the calendar, Escape closes it" || no "calendar: no change in its region"
exit $fail
