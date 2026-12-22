#!/bin/sh
# A terminal that dies at start (feature-terminal-dies-at-start): the chosen
# terminal is installed but exits at once without a window; MOD+T then
# starts the next installed one (foot) and says so.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip termfail.sh: no foot"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/cfg"
printf '#!/bin/sh\necho started >> %s/bad.log\nexit 3\n' "$T" > "$T/bin/badterm"; chmod +x "$T/bin/badterm"
PATH="$T/bin:$PATH" PANORAMA_TERM=badterm XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
timeout 30 "$OUT/panorama" -s "
	sleep 1; wtype -M alt t -m alt; sleep 5
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/state
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ -f "$T/bad.log" ] && grep -q "terminal badterm exited at start (status 3)" "$T/log" && grep -q '^win .*app=foot' "$T/state" &&
	ok "a terminal that exits at start: the next one (foot) comes instead" ||
	no "bad started: $([ -f "$T/bad.log" ] && echo yes || echo no); log: $(grep -i 'terminal' "$T/log" | tail -2); windows: $(grep -c '^win' "$T/state")"
exit $fail
