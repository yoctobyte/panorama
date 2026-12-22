#!/bin/sh
# Robustness (IDEAS 91), headless, no GPU: what panorama-session does when
# Panorama crashes or hangs, and safe mode.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export XDG_RUNTIME_DIR=$T XDG_CONFIG_HOME=$T/config PANORAMA_MOD=alt WLR_BACKENDS=headless \
	WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 PANORAMA_ANY_TTY=1 PANORAMA_HANG=3
S=$ROOT/tools/panorama-session
fail=0
ok() { echo "ok   $1"; }
no() { echo "FAIL $1"; fail=1; }

# 1. crashes every time: restarted, then safe mode, then it gives up
timeout 90 "$S" 2 'sleep 1.5; kill -SEGV $PANORAMA_PID' > "$T/crash.out" 2>&1
runs=$(grep -c '^Panorama ended' "$T/crash.out")
[ "$runs" = 4 ] && ok "crash loop: 4 runs, then it stops" || no "crash loop: $runs runs"
grep -q 'starting it again in safe mode' "$T/crash.out" && ok "crash loop: safe mode from the second restart" || no "no safe mode"
grep -q 'giving up' "$T/crash.out" && ok "crash loop: gives the console back" || no "did not give up"
ls "$T"/panorama-session.log.[1-5] >/dev/null 2>&1 && ok "old logs kept" || no "no old logs"

# 2. hangs once: killed, started again, then ends cleanly
timeout 60 "$S" 2 "if [ -e $T/hung ]; then sleep 1; kill \$PANORAMA_PID; else touch $T/hung; sleep 1.5; kill -STOP \$PANORAMA_PID; fi" > "$T/hang.out" 2>&1
grep -q 'no heartbeat' "$T/hang.out" && ok "hang: noticed and killed" || no "hang not noticed"
[ "$(grep -c '^Panorama ended' "$T/hang.out")" = 2 ] && grep -q 'ended (status 0)' "$T/hang.out" && ok "hang: started again, then a clean end" || no "hang: $(grep '^Panorama ended' "$T/hang.out" | tr '\n' ' ')"

# 3. a clean end is not restarted
timeout 30 "$S" 2 'sleep 1; kill $PANORAMA_PID' > "$T/clean.out" 2>&1
[ "$(grep -c '^Panorama ended' "$T/clean.out")" = 1 ] && ok "clean end: no restart" || no "clean end restarted"

# 3b. a dead GPU driver (the kernel: the reset failed): no restarts, the way out said
printf '[  812.1] amdgpu 0000:01:00.0: amdgpu: GPU reset begin!\n[  812.9] amdgpu 0000:01:00.0: amdgpu: GPU reset(2) failed\n' > "$T/kmsg"
PANORAMA_KMSG=$T/kmsg XDG_CACHE_HOME=$T/cache timeout 30 "$S" 2 'sleep 1; kill -SEGV $PANORAMA_PID' > "$T/dead.out" 2>&1
[ "$(grep -c '^Panorama ended' "$T/dead.out")" = 1 ] && grep -q 'graphics driver failed.*reboot' "$T/dead.out" && [ -s "$T/cache/panorama/gpu-dead" ] &&
	ok "dead GPU driver: no useless restarts; reboot is said (console, log, a file for ssh)" || no "dead GPU: $(grep -c '^Panorama ended' "$T/dead.out") runs; $(tail -2 "$T/dead.out")"

# 4. safe mode ignores a broken settings file and starts no helpers
mkdir -p "$T/config/panorama"; printf 'layout = free\nterminal = \001\n' > "$T/config/panorama/config"
PANORAMA_SAFE=1 timeout 20 "$ROOT/work/build/ref/panorama" -s 'sleep 1; kill $PANORAMA_PID' > "$T/safe.log" 2>&1
grep -q 'SAFE MODE' "$T/safe.log" && ok "safe mode: says so" || no "safe mode not announced"
grep -q 'helper .* started' "$T/safe.log" && no "safe mode started helpers" || ok "safe mode: no helpers"

# 5. always a terminal: the chosen one missing -> the next installed, in front
B=$ROOT/work/build/ref/panorama
PANORAMA_TERM=nosuchterm timeout 20 "$B" -s 'foot & sleep 1; wtype -M alt -k f -m alt; sleep 0.5; wtype -M ctrl -M alt -k t -m alt -m ctrl; sleep 1.5; echo get all | nc -U -q1 $PANORAMA_STATE > '"$T"'/term.state; kill $PANORAMA_PID' > "$T/term.log" 2>&1
grep -q 'nosuchterm is not installed: starting' "$T/term.log" && ok "terminal: falls back to an installed one" || no "no terminal fallback"
grep -q 'state=maximized focus=1' "$T/term.state" && ok "terminal: in front over a full screen app" || no "emergency terminal not in front"

# 6. no terminal at all: a notice, no crash
P=$PATH
timeout 15 env PATH=/nonexistent "$B" -s "PATH=$P; sleep 0.5; wtype -M ctrl -M alt -k t -m alt -m ctrl; sleep 0.5; kill \$PANORAMA_PID" > "$T/noterm.log" 2>&1
grep -q 'no terminal installed' "$T/noterm.log" && ok "no terminal: says so" || no "no terminal: silent"

# 7. memory: apps go before Panorama when it runs out
timeout 20 "$B" -s 'foot & for i in $(seq 40); do echo get all | nc -U -q1 $PANORAMA_STATE > '"$T"'/oom.state; grep -q ^win '"$T"'/oom.state && break; sleep 0.2; done; a=$(grep -o "pid=[0-9]*" '"$T"'/oom.state | head -1 | cut -d= -f2); echo "$(cat /proc/$PANORAMA_PID/oom_score_adj) $(cat /proc/$a/oom_score_adj)" > '"$T"'/oom; kill $PANORAMA_PID' > /dev/null 2>&1
read me app < "$T/oom" 2>/dev/null
[ -n "$app" ] && [ "$app" -gt "$me" ] && ok "memory: an app ($app) is killed before Panorama ($me)" || no "oom_score_adj: panorama $me app $app"

# 8. GPU reset (a lost renderer, on the CPU renderer here): three in a row;
# Panorama lives, the open app is still drawn (not the background), a new
# app starts
PANORAMA_TEST_GPU_RESET=1 timeout 25 "$B" -s 'foot & sleep 3.6; grim -g "300,300 1x1" -t ppm '"$T"'/px.ppm; foot & n=0; for i in $(seq 50); do n=$(echo get all | nc -U -q1 $PANORAMA_STATE | grep -c "^win"); [ "$n" -ge 2 ] && break; sleep 0.2; done; echo $n > '"$T"'/reset.n; kill $PANORAMA_PID' > "$T/reset.log" 2>&1
st=$?
n=$(grep -c 'GPU reset: new renderer' "$T/reset.log")
[ "$st" = 0 ] && [ "$n" -ge 3 ] && ok "GPU reset: $n resets survived" || no "GPU reset: status $st, $n resets"
px=$(tail -c 3 "$T/px.ppm" 2>/dev/null | od -An -tu1 | tr -s ' ')
case "$px" in " 35 35 35"|" 34 34 34"|" 36 36 36") ok "GPU reset: the app is still drawn ($px)" ;; *) no "GPU reset: app pixel $px (blank?)" ;; esac
[ "$(cat "$T/reset.n" 2>/dev/null)" = 2 ] && ok "GPU reset: a new app starts" || no "GPU reset: windows $(cat "$T/reset.n" 2>/dev/null)"

# 9. Xwayland killed: Panorama lives, the next X11 app gets a new one
if command -v xterm >/dev/null && command -v Xwayland >/dev/null; then
	timeout 30 "$B" -s 'xterm & sleep 3; kill -9 $(pgrep -f "Xwayland $DISPLAY "); sleep 1.5; xterm & n=0; for i in $(seq 50); do n=$(echo get all | nc -U -q1 $PANORAMA_STATE | grep -c "^win.*x11="); [ "$n" -ge 1 ] && break; sleep 0.2; done; echo $n > '"$T"'/x.n; kill $PANORAMA_PID' > "$T/x.log" 2>&1
	st=$?
	[ "$st" = 0 ] && [ "$(cat "$T/x.n" 2>/dev/null)" = 1 ] && ok "Xwayland killed: Panorama lives, a new X11 app opens" || no "Xwayland: status $st, X11 windows $(cat "$T/x.n" 2>/dev/null)"
else
	echo "skip Xwayland (no xterm or Xwayland)"
fi

# 10. no font: no text, but windows, keys and the terminal key still work
PANORAMA_FONT=none timeout 20 "$B" -s 'sleep 0.5; wtype -M ctrl -M alt -k t -m alt -m ctrl; sleep 1.2; wtype -M alt -k slash -m alt; sleep 0.5; echo get all | nc -U -q1 $PANORAMA_STATE | grep -c ^win > '"$T"'/font.n; kill $PANORAMA_PID' > "$T/font.log" 2>&1
st=$?
[ "$st" = 0 ] && [ "$(cat "$T/font.n" 2>/dev/null)" = 1 ] && ok "no font: still works" || no "no font: status $st, windows $(cat "$T/font.n" 2>/dev/null)"

# 11. a broken settings file (normal mode): bad values fall back to defaults
mkdir -p "$T/bad/panorama"
printf 'layout = sideways\nrender = \001\002\nauto_level = 99\nunpack = \nterminal = \nnonsense\n= x\n%%s%%s%%n\n' > "$T/bad/panorama/config"
head -c 3000 /dev/urandom >> "$T/bad/panorama/config"
XDG_CONFIG_HOME=$T/bad timeout 20 "$B" -s 'sleep 0.5; wtype -M alt -k t -m alt; sleep 1.2; echo get all | nc -U -q1 $PANORAMA_STATE > '"$T"'/bad.state; kill $PANORAMA_PID' > "$T/bad.log" 2>&1
st=$?
[ "$st" = 0 ] && grep -q '^win' "$T/bad.state" && ok "broken settings file: defaults, a terminal opens" || no "broken settings: status $st"

# 12. a helper that crashes at once, over and over: backoff, Panorama lives
mkdir -p "$T/bin"; cp "$ROOT"/work/build/ref/panorama* "$T/bin/"
printf '#!/bin/sh\nexit 1\n' > "$T/bin/panorama-status"; chmod +x "$T/bin/panorama-status"
timeout 20 "$T/bin/panorama" -s 'sleep 6; kill $PANORAMA_PID' > "$T/helper.log" 2>&1
st=$?
n=$(grep -c 'helper panorama-status went down' "$T/helper.log")
[ "$st" = 0 ] && [ "$n" -ge 2 ] && [ "$n" -le 4 ] && ok "crashing helper: $n restarts in 6 s (backoff), Panorama lives" || no "crashing helper: status $st, $n restarts"

# 13. every surface is told its scale (fractional-scale): mpv died without it
timeout 15 "$B" -s 'WAYLAND_DEBUG=1 foot > '"$T"'/fs.log 2>&1 & sleep 1.5; kill $PANORAMA_PID' > /dev/null 2>&1
grep -q 'preferred_scale(120)' "$T/fs.log" && ok "fractional scale: apps are told 1.0" || no "no preferred_scale sent"
exit $fail
