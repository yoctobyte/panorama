#!/bin/sh
# The tray (IDEAS 79) and its menus (78): a test tray app (tests/tray_item.py)
# registers; a right click on it in the tray tile shows its dbusmenu, a
# click on an entry reaches the app as a dbusmenu Event. A notification's
# image-data hint lands in the icon cache as pixels.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${PANORAMA_OUT:-$ROOT/work/build/ref}
command -v dbus-run-session >/dev/null && command -v gdbus >/dev/null && command -v notify-send >/dev/null &&
	python3 -c 'import gi; gi.require_version("Gio", "2.0")' 2>/dev/null || { echo "skip tray.sh: no dbus-run-session, gdbus, notify-send or python3-gi"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg" "$T/run"; chmod 700 "$T/run"
export XDG_CONFIG_HOME="$T/cfg" XDG_RUNTIME_DIR="$T/run" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
unset DBUS_SESSION_BUS_ADDRESS
timeout 40 dbus-run-session -- "$OUT/panorama" -s "
	sleep 0.5; python3 $ROOT/tests/tray_item.py $T/item.log 2>/dev/null & sleep 1.5
	wtype -M alt y -m alt; sleep 1.5
	$OUT/vptr move 200 116 down right up right; sleep 1; $OUT/vptr move 300 166; sleep 0.3; grim $T/menu.png
	$OUT/vptr down up; sleep 1
	gdbus call --session --dest org.freedesktop.Notifications --object-path /org/freedesktop/Notifications \
		--method org.freedesktop.Notifications.Notify pic 0 '' 'With a picture' '' '[]' \
		\"{'image-data': <(2, 2, 8, true, 8, 4, [byte 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255])>}\" 5000 > $T/notify.out 2>&1
	notify-send -i foot -a term 'Named icon' 'the app asks for it'
	sleep 2.5; echo get all notes | nc -U -q1 \$PANORAMA_STATE > $T/notes
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q 'registered' "$T/item.log" && grep -q 'tray menu: 5 items' "$T/log" && ok "right click: the app's dbusmenu (5 entries)" || no "tray menu: $(cat "$T/item.log" | tr '\n' ' ') $(grep 'tray menu' "$T/log")"
grep -q 'menu Event 1 clicked' "$T/item.log" && ok "a click on an entry reaches the app (dbusmenu Event)" || no "menu click: $(tr '\n' ' ' < "$T/item.log")"
# a 2x2 picture: PIC1, 2, 2, then four opaque red pixels
pic=$(for f in "$T"/run/panorama-icons/*-48.raw; do [ "$(od -An -tu4 -N12 "$f" | awk '{print $2, $3}')" = "2 2" ] && od -An -tx4 -j12 -N4 "$f"; done | tr -d ' ')
[ "$pic" = "ffff0000" ] && ok "notification image-data: its pixels in the icon cache" || no "image-data: '$pic' $(cat "$T/notify.out")"
grep -q '^note .* icon=note:[0-9]*:[0-9]* app=pic' "$T/notes" && ok "state: the note names its picture (icon=note:..)" || no "note icon: $(grep '^note' "$T/notes")"
grep -q '^icons generation=[1-9]' "$T/notes" && ok "the notifications app asks for an icon it lacks; the compositor fetches it" || no "icon request: $(grep -c . "$T/notes") lines, no icons line"
exit $fail
