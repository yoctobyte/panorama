#!/bin/sh
# Keyboard layouts (feature-keyboard-layouts): from Panorama's config;
# else GNOME's input sources (a stand-in gsettings here); else one.
# MOD+Shift+Space: the next. (A real keyboard switching: qemu-check.sh.)
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }
mkdir -p "$T/bin"
cat > "$T/bin/gsettings" <<'G'
#!/bin/sh
case "$*" in
*" sources") echo "[('xkb', 'us'), ('ibus', 'mozc-jp'), ('xkb', 'us+alt-intl')]" ;;
*xkb-options) echo "['compose:ralt']" ;;
esac
G
chmod +x "$T/bin/gsettings"
run() {   # config, extra env
	rm -rf "$T/cfg"; mkdir -p "$T/cfg/panorama"; printf '%s\n' "$1" > "$T/cfg/panorama/config"
	env -u XKB_DEFAULT_LAYOUT $2 XDG_CONFIG_HOME="$T/cfg" PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 \
	timeout 20 "$OUT/panorama" -s "sleep 1; echo get all | nc -U -q1 \$PANORAMA_STATE | grep ^keyboard > $T/a
		wtype -M alt -M shift -k space -m shift -m alt; sleep 0.5; echo get all | nc -U -q1 \$PANORAMA_STATE | grep ^keyboard > $T/b
		kill \$PANORAMA_PID" > "$T/log" 2>&1
}
run "keyboard_layouts = us, de(nodeadkeys)" "PATH=$T/bin:$PATH"
grep -q 'layout=us index=1 of=2' "$T/a" && grep -q 'layout=de(nodeadkeys) index=2 of=2' "$T/b" && ok "config: us, de(nodeadkeys); MOD+Shift+Space: de" || no "config: $(cat "$T/a" "$T/b")"
run "" "PATH=$T/bin:$PATH"
grep -q 'layout=us index=1 of=2' "$T/a" && grep -q 'layout=us(alt-intl) index=2' "$T/b" && grep -q 'options compose:ralt' "$T/log" && ok "GNOME's input sources (xkb ones, its options); ibus left out" || no "gnome: $(cat "$T/a" "$T/b") $(grep 'keyboard:' "$T/log")"
run "" "PANORAMA_NO_GNOME_KEYBOARD=1"
grep -q 'of=1' "$T/a" && grep -q 'of=1' "$T/b" && ok "one layout: MOD+Shift+Space only says so" || no "one: $(cat "$T/a" "$T/b")"
exit $fail
