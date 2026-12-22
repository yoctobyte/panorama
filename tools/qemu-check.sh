#!/bin/sh
# One console run in the VM (test-qemu-console): Panorama on DRM/KMS with
# libseat and libinput, driven from outside through the QEMU monitor.
# Covers, in one boot:
#   1. start: the state API answers; win95's taskbar on the console (a screendump)
#   2. a real key through libinput (monitor sendkey MOD+T): a terminal opens
#   3. a crash (SIGSEGV): panorama-session starts it again; a second crash:
#      again, now in safe mode
#   4. Ctrl+Alt+Backspace: a clean end, not restarted; the VM powers off
#   5. touch (a virtio multitouch screen, QMP): a tap on win95's Start
#      button opens the start menu (feature-touch)
#   6. keyboard layouts us,de: MOD+Shift+Space switches the real keyboard
#      to de (feature-keyboard-layouts)
#   7. a GPU reset (the renderer lost, SIGRTMIN+3 with
#      PANORAMA_TEST_GPU_RESET=signal) on DRM: a new renderer, the screen and
#      the terminal still drawn, the app still there (feature-gpu-reset-recovery)
#   tools/qemu-check.sh [OUT]     (default work/qemu/check; needs tools/qemu-console.sh build once)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-$ROOT/work/qemu/check}
rm -rf "$OUT"; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
command -v qemu-system-x86_64 >/dev/null || { echo "skip: no qemu"; exit 0; }
# inside the VM, as Panorama's startup command; each start runs it again
cat > "$OUT/inner.sh" <<'EOF'
#!/bin/sh
n=$(( $(cat /out/runs 2>/dev/null || echo 0) + 1 )); echo $n > /out/runs
sleep 3
echo get all | nc -U -q1 "$PANORAMA_STATE" > /out/state$n 2>&1
touch /out/ready$n
case $n in
1)	while [ ! -f /out/keyed ]; do sleep 0.5; done
	# foot's first start in a fresh VM can be slow (font cache): wait for
	# it up to 30 s rather than a fixed time (bug-qemu-foot-flaky)
	i=0; while [ $i -lt 60 ]; do
		echo get all | nc -U -q1 "$PANORAMA_STATE" > /out/state1b 2>&1
		grep -q '^win .*app=foot' /out/state1b && break
		sleep 0.5; i=$((i + 1))
	done
	echo "foot after $((i / 2)) s (60 polls max: $i)" > /out/foot-wait
	# case 7: a GPU reset, with a screendump before and after
	touch /out/foot-up; while [ ! -f /out/shot1 ]; do sleep 0.3; done
	kill -37 "$PANORAMA_PID"   # SIGRTMIN+3 (glibc: 34 + 3)
	sleep 2
	echo get all | nc -U -q1 "$PANORAMA_STATE" > /out/state-reset 2>&1
	touch /out/reset; while [ ! -f /out/shot2 ]; do sleep 0.3; done
	kill -SEGV "$PANORAMA_PID" ;;
2)	kill -SEGV "$PANORAMA_PID" ;;
esac
EOF
chmod +x "$OUT/inner.sh"
mon() { printf '%s\n' "$1" | nc -U -q1 "$OUT/monitor.sock" >/dev/null 2>&1; }
# a touch tap through QMP at (x, y) in 0..32767
tap() {
	python3 -I - "$OUT/qmp.sock" "$1" "$2" <<'PY'
import json, socket, sys, time
s = socket.socket(socket.AF_UNIX); s.connect(sys.argv[1]); f = s.makefile("rw")
def cmd(c):
    f.write(json.dumps(c) + "\n"); f.flush()
    while True:
        r = json.loads(f.readline())
        if "return" in r or "error" in r: return r
f.readline(); cmd({"execute": "qmp_capabilities"})
x, y = int(sys.argv[2]), int(sys.argv[3])
ev = lambda t, axis, v: {"type": "mtt", "data": {"type": t, "slot": 0, "tracking-id": 7, "axis": axis, "value": v}}
print(cmd({"execute": "input-send-event", "arguments": {"events": [ev("begin", "x", x), ev("data", "x", x), ev("data", "y", y)]}}))
time.sleep(0.15)
print(cmd({"execute": "input-send-event", "arguments": {"events": [ev("end", "x", x)]}}))
PY
}
wait_for() { i=0; while [ ! -e "$OUT/$1" ] && [ $i -lt "$2" ]; do sleep 1; i=$((i + 1)); done; [ -e "$OUT/$1" ]; }
PANORAMA_SESSION_ENV="PANORAMA_THEME=win95 PANORAMA_TEST_GPU_RESET=signal XKB_DEFAULT_LAYOUT=us,de WLR_RENDERER=pixman __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json" QEMU_EXTRA="-device virtio-multitouch-pci -qmp unix:$OUT/qmp.sock,server,nowait" QEMU_TIMEOUT=420 "$ROOT/tools/qemu-console.sh" run "$OUT" "sh /out/inner.sh" &
VM=$!
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
if wait_for ready1 200; then
	mon "screendump $OUT/taskbar.ppm"; sleep 1
	mon "sendkey meta_l-t"; sleep 2
	mon "screendump $OUT/before-tap.ppm"; sleep 0.3
	tap 400 32500 > "$OUT/tap.log" 2>&1; sleep 1.5; mon "screendump $OUT/touch.ppm"; sleep 0.5
	mon "sendkey esc"; sleep 0.5
	mon "sendkey meta_l-shift-spc"; sleep 1   # case 6: the next keyboard layout
	touch "$OUT/keyed"
	wait_for foot-up 60 && { mon "screendump $OUT/pre-reset.ppm"; sleep 0.5; touch "$OUT/shot1"; }
	wait_for reset 30 && { mon "screendump $OUT/reset.ppm"; sleep 0.5; touch "$OUT/shot2"; }
else
	no "Panorama did not come up: $(tail -3 "$OUT/console.log" 2>/dev/null)"
fi
wait_for ready3 150 && { sleep 2; mon "screendump $OUT/safe.ppm"; mon "sendkey ctrl-alt-backspace"; }
wait $VM
L=$OUT/panorama-session.log
grep -q '^layout ' "$OUT/state1" 2>/dev/null && ok "console: Panorama up on DRM, the state API answers" || no "state1: $(head -2 "$OUT/state1" 2>/dev/null)"
grep -q '^win .*app=foot' "$OUT/state1b" 2>/dev/null && ok "console: MOD+T through libinput opened a terminal" || no "no foot after MOD+T: $(grep -c '^win' "$OUT/state1b" 2>/dev/null) windows; $(cat "$OUT/foot-wait" 2>/dev/null)"
[ -f "$OUT/foot-wait" ] && echo "     ($(cat "$OUT/foot-wait"))"
[ -f "$OUT/ready2" ] && ok "console: after a crash panorama-session starts it again" || no "no second start"
grep -q 'starting in safe mode' "$L"* 2>/dev/null && [ -f "$OUT/ready3" ] && ok "console: after the second crash, safe mode" || no "safe mode: $(grep -h 'panorama-session:' "$L"* 2>/dev/null | tail -3)"
grep -q 'session ended' "$OUT/guest.log" 2>/dev/null && [ ! -f "$OUT/ready4" ] && ok "console: Ctrl+Alt+Backspace ends it cleanly, no restart" || no "end: $(tail -2 "$OUT/guest.log" 2>/dev/null)"
python3 -c "
from PIL import Image
im = Image.open('$OUT/taskbar.ppm').convert('RGB'); w, h = im.size
print('ok   console: win95 taskbar at the bottom (%dx%d)' % (w, h) if im.getpixel((w // 2, h - 4)) == (192, 192, 192) else 'FAIL taskbar pixel %s' % (im.getpixel((w // 2, h - 4)),))
" 2>/dev/null || no "no screendump"
python3 -c "
from PIL import Image
im = Image.open('$OUT/touch.ppm').convert('RGB'); w, h = im.size
# the start menu: a grey (win95) panel over the teal desktop, above Start
p = im.getpixel((60, h - 120))
print('ok   console: a touch tap on Start opens the start menu' if p != (0, 128, 128) else 'FAIL touch: no start menu (pixel %s); %s' % (p, open('$OUT/tap.log').read().strip()[:200]))
" 2>/dev/null || no "no touch screendump"
grep -q '^keyboard .*index=2 of=2 active=German' "$OUT/state1b" 2>/dev/null && ok "console: MOD+Shift+Space: the keyboard switched to the second layout (de)" || no "keyboard: $(grep '^keyboard' "$OUT/state1b" 2>/dev/null)"
grep -q 'GPU reset: new renderer' "$L"* 2>/dev/null && grep -q '^win .*app=foot' "$OUT/state-reset" 2>/dev/null && ok "console: GPU reset on DRM: a new renderer, the terminal still there" || no "GPU reset: $(grep -h 'GPU reset' "$L"* 2>/dev/null | tail -2)"
python3 -c "
from PIL import Image
a = Image.open('$OUT/pre-reset.ppm').convert('RGB'); b = Image.open('$OUT/reset.ppm').convert('RGB')
w, h = a.size; same = sum(1 for p, q in zip(a.getdata(), b.getdata()) if p == q) / (w * h)
print(('ok   console: GPU reset: the screen drawn again as before (%.1f%% the same)' if same > 0.9 else 'FAIL GPU reset: the screen changed (%.1f%% the same)') % (same * 100))
" 2>/dev/null || no "no GPU reset screendumps"
grep -q 'touch: ' "$L"* 2>/dev/null || echo "     (no touch device in the log)"
exit $fail
