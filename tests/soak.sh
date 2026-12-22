#!/bin/sh
# A long session in short (poke 2026-12-04: leaks): SOAK_CYCLES (default
# 40) rounds of open and close a terminal, overview, bars, search, the
# walk. Panorama's open files, child processes and zombies must not
# grow; its memory may grow a little (caches: icons, text), not per round.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
command -v foot >/dev/null || { echo "skip soak.sh: no foot"; exit 0; }
N=${SOAK_CYCLES:-40}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/cfg"
cat > "$T/round.sh" <<'R'
#!/bin/sh
# one round; $1 the file to append Panorama's numbers to
foot --app-id=soak sh -c 'sleep 30' & F=$!; sleep 0.8
wtype -M alt -k Tab -m alt; sleep 0.3; wtype -M alt -k Tab -m alt; sleep 0.2
wtype -M alt -k b -m alt; sleep 0.3; wtype -k Escape; sleep 0.2
wtype -M alt -k space -m alt; sleep 0.3; wtype "so"; sleep 0.3; wtype -k Escape; sleep 0.2
wtype -M alt -k p -k p -m alt; sleep 0.3
kill $F; sleep 0.5
P=$PANORAMA_PID
rss=$(awk '/^VmRSS:/ { print $2 }' /proc/$P/status)
fds=$(ls /proc/$P/fd | wc -l)
kids=$(ps --ppid $P -o stat= | wc -l)
zomb=$(ps --ppid $P -o stat= | grep -c Z)
hrss=$(ps --ppid $P -o rss= | awk '{ s += $1 } END { print s + 0 }')   # the helpers
echo "$rss $fds $kids $zomb $hrss" >> "$1"
R
chmod +x "$T/round.sh"
XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 \
timeout $((N * 6 + 60)) "$OUT/panorama" -s "foot --app-id=stay sh -c 'sleep 600' & sleep 2
	i=0; while [ \$i -lt $N ]; do $T/round.sh $T/nums; i=\$((i + 1)); done
	kill \$PANORAMA_PID" > "$T/log" 2>&1
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
[ "$(wc -l < "$T/nums")" -ge "$N" ] || { echo "FAIL soak: only $(wc -l < "$T/nums") rounds"; exit 1; }
set -- $(sed -n 10p "$T/nums"); r1=$1 f1=$2 k1=$3 h1=$5
set -- $(tail -n 1 "$T/nums"); r2=$1 f2=$2 k2=$3 z2=$4 h2=$5
echo "     round 10: rss ${r1} kB, fds $f1, children $k1; round $N: rss ${r2} kB, fds $f2, children $k2, zombies $z2"
[ "$f2" -le $((f1 + 2)) ] && ok "open files steady ($f1 -> $f2)" || no "open files grow: $f1 -> $f2"
[ "$k2" -le "$k1" ] && [ "$z2" = 0 ] && ok "no child processes or zombies pile up" || no "children $k1 -> $k2, zombies $z2"
# per round after the warm-up: under 100 kB
grow=$(( (r2 - r1) / (N - 10) ))
[ "$grow" -lt 100 ] && ok "memory steady: $grow kB a round" || no "memory grows $grow kB a round ($r1 -> $r2 kB)"
hgrow=$(( (h2 - h1) / (N - 10) ))
echo "     helpers: ${h1} -> ${h2} kB"
[ "$hgrow" -lt 100 ] && ok "helpers' memory steady: $hgrow kB a round" || no "helpers grow $hgrow kB a round"
exit $fail
