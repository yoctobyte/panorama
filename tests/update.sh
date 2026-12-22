#!/bin/sh
# Update in place (IDEAS 100): SIGUSR2 (= MOD+U) restarts into the build at
# Panorama's own path and keeps the layout: the same apps in the same cells,
# the same one in front with the focus; a build that cannot start is refused
# and Panorama stays. Runs from a copy, so the broken build harms nothing.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC=${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir "$T/bin" && cp "$(dirname "$SRC")"/panorama* "$T/bin/"
export XDG_CONFIG_HOME="$ROOT/work/test-config" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1
timeout 70 "$T/bin/panorama" -s "
	s() { echo get all | nc -U -q1 \$PANORAMA_STATE | grep '^win' > $T/\$1.raw
		sed 's/ pid=[0-9]*//;s/ tile=.*cell=/ cell=/;s/ sub=.*//;s/id=[0-9]* //' $T/\$1.raw | sort > $T/\$1
		p=\$(grep 'focus=1' $T/\$1.raw | sed 's/.* pid=\([0-9]*\).*/\1/'); tr '\0' ' ' < /proc/\$p/cmdline > $T/\$1.front; }
	cd /tmp; foot -T one & sleep 1; foot -T two & sleep 1; foot -T three & sleep 1.5
	wlrctl pointer move -5000 -5000; wlrctl pointer move 1680 135; sleep 0.3; wlrctl pointer click left; sleep 1
	s before; kill -USR2 \$PANORAMA_PID
	for i in \$(seq 40); do sleep 0.5; [ \$(echo get all | nc -U -q1 \$PANORAMA_STATE 2>/dev/null | grep -c '^win') -ge 3 ] && break; done
	sleep 1; s after
	mv $T/bin/panorama $T/bin/panorama.good; printf '#!/bin/sh\nexit 1\n' > $T/bin/panorama; chmod +x $T/bin/panorama
	kill -USR2 \$PANORAMA_PID; sleep 3; s still
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ "$(wc -l < "$T/before")" = 3 ] && cmp -s "$T/before" "$T/after" && ok "update: the same apps in the same cells" ||
	no "layout: before $(tr '\n' ';' < "$T/before") after $(tr '\n' ';' < "$T/after" 2>/dev/null)"
grep -q 'two' "$T/before.front" && grep -q 'two' "$T/after.front" && ok "update: the same app in front, with the focus" ||
	no "front: before '$(cat "$T/before.front")' after '$(cat "$T/after.front" 2>/dev/null)'"
grep -q 'failed its test' "$T/log" && cmp -s "$T/after" "$T/still" && ok "a broken build is refused; Panorama stays" || no "broken build"
exit $fail
