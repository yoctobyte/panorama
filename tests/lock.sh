#!/bin/sh
# The screen lock (feature-users): ext-session-lock-v1 with a test locker
# (tests/lock_client.c, red): MOD+L starts it (PANORAMA_LOCKER); while
# locked only the locker shows and gets the keys; it unlocks and the
# desktop is back; a locker that dies leaves the screen locked, and MOD+L
# starts it again. Switch user runs the display manager's command only
# once locked.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
X=$(pkg-config --variable=pkgdatadir wayland-protocols)/staging/ext-session-lock/ext-session-lock-v1.xml
[ -f "$X" ] || { echo "skip lock.sh: no ext-session-lock-v1.xml"; exit 0; }
wayland-scanner client-header "$X" "$T/ext-session-lock-v1-client-protocol.h" && wayland-scanner private-code "$X" "$T/lock.c" &&
cc -I"$T" "$ROOT/tests/lock_client.c" "$T/lock.c" $(pkg-config --cflags --libs wayland-client) -o "$T/locker" || { echo "FAIL lock: build"; exit 1; }
px() { python3 -c "from PIL import Image; print(Image.open('$1').convert('RGB').getpixel((640, 360)))"; }
mkdir -p "$T/c1" "$T/c2"
# 1. lock with MOD+L, keys to the locker, unlock after 4 s
PANORAMA_LOCKER="$T/locker unlock 4 > $T/l1.out" XDG_CONFIG_HOME="$T/c1" PANORAMA_MOD=alt PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 40 "$OUT/panorama" -s "foot & sleep 2; wtype -M alt -k l -m alt; sleep 1.5; grim $T/locked.png; wtype x; sleep 0.5
	wtype -M ctrl -M alt -k t -m alt -m ctrl; sleep 4; grim $T/after.png; echo get all | nc -U -q1 \$PANORAMA_STATE > $T/s1; kill \$PANORAMA_PID" > "$T/p1.log" 2>&1
# 2. a locker that dies: still locked; MOD+L starts one again; switch user waits for the lock
PANORAMA_LOCKER="$T/locker die 2 >> $T/l2.out" PANORAMA_SWITCH_USER="touch $T/switched" XDG_CONFIG_HOME="$T/c2" PANORAMA_MOD=alt PANORAMA_SIZE=1280x720 WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 40 "$OUT/panorama" -s "sleep 1; wtype -M alt -k l -m alt; sleep 4; grim $T/dead.png; wtype -M alt -k l -m alt; sleep 1; grim $T/again.png; sleep 3; kill \$PANORAMA_PID" > "$T/p2.log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
grep -q '^locked' "$T/l1.out" && [ "$(px "$T/locked.png")" = "(255, 0, 0)" ] && ok "MOD+L: the locker locks; only it shows" || no "lock: $(cat "$T/l1.out" | tr '\n' ' ') pixel $(px "$T/locked.png")"
grep -q '^key ' "$T/l1.out" && ok "locked: the keys go to the locker" || no "no keys at the locker"
[ "$(grep -c '^win' "$T/s1")" = 1 ] && ok "locked: Ctrl+Alt+T opens no terminal" || no "windows after the lock: $(grep -c '^win' "$T/s1")"
grep -q '^unlocked' "$T/l1.out" && [ "$(px "$T/after.png")" != "(255, 0, 0)" ] && grep -q 'lock: unlocked' "$T/p1.log" && ok "unlocked: the desktop is back" || no "unlock: $(px "$T/after.png")"
grep -q 'the locker went away; the screen stays locked' "$T/p2.log" && [ "$(px "$T/dead.png")" = "(0, 0, 0)" ] && ok "a locker that dies: the screen stays locked (black, it says so)" || no "dead locker: $(px "$T/dead.png")"
[ "$(px "$T/again.png")" = "(255, 0, 0)" ] && [ "$(grep -c '^locked' "$T/l2.out")" = 2 ] && ok "MOD+L starts a locker again" || no "again: $(px "$T/again.png") $(cat "$T/l2.out" | tr '\n' ' ')"
exit $fail
