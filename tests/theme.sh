#!/bin/sh
# Themes (IDEAS 105): the loader, the checker, wishes, live reload.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$(dirname "${PANORAMA_BIN:-$ROOT/work/build/ref/panorama}")
PT=$OUT/panorama-theme
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
ok() { echo "ok   $1"; }; no() { echo "FAIL $1"; fail=1; }

for t in panorama win95 ubuntu; do
	"$PT" check $t > "$T/c" 2>&1 && ok "shipped theme $t: no errors" || { no "theme $t"; cat "$T/c"; }
done
mkdir -p "$T/wish"; printf 'inherit: win95\nbehaviour:\n  minimize: hidden\n' > "$T/wish/theme.yaml"
"$PT" wants "$T/wish" | grep -q 'behaviour.minimize: hidden: not supported yet' &&
	ok "a wish Panorama cannot do yet (minimize: hidden) is reported as such" || no "wishes: $("$PT" wants "$T/wish" | head -3)"

mkdir -p "$T/bad" "$T/kid"
cat > "$T/bad/theme.yaml" <<'Y'
color:
  surfce: "#123456"        # a typo
  accent: "#12345"         # not a colour
  text: #ffffff            # no quotes: accepted
behaviour:
  focus: hover             # known, not supported yet
  wobbly_windows: yes      # unknown: a wish
Y
"$PT" check "$T/bad" > "$T/c" 2>&1; rc=$?
[ $rc = 1 ] && grep -q 'unknown key "color.surfce"' "$T/c" && grep -q 'color.accent: "#12345" is not a colour' "$T/c" &&
	ok "checker: a typo is a warning, a bad colour an error (exit 1)" || { no "checker"; cat "$T/c"; }
grep -q 'behaviour.focus: hover: not supported yet' "$T/c" && grep -q 'wobbly_windows: yes: Panorama has no such behaviour' "$T/c" &&
	ok "behaviour wishes: known-not-yet and unknown both kept" || no "wishes: $(cat "$T/c")"
"$PT" dump "$T/bad" | grep -q '  text: "#ffffff"' && ok "a colour without quotes works" || no "unquoted colour"

cat > "$T/kid/theme.yaml" <<'Y'
inherit: win95
color: { accent: "#ff0000" }
menu:
  surface: "#10203080"
Y
"$PT" dump "$T/kid" > "$T/d"
grep -q 'accent: "#ff0000"' "$T/d" && grep -q 'desktop: "#008080"' "$T/d" && grep -q '  surface: "#c0c0c0"' "$T/d" &&
	ok "inherit: own values over the base's (win95's desktop kept)" || { no "inherit"; cat "$T/d"; }

# the compositor: the theme's desktop, and an edit shows at once
command -v python3 >/dev/null && python3 -c 'import PIL' 2>/dev/null || { echo "skip live: no python3 PIL"; exit $fail; }
mkdir -p "$T/live"
echo 'color: { desktop: "#ff0000" }' > "$T/live/theme.yaml"
export PANORAMA_MOD=alt WLR_BACKENDS=headless WLR_RENDERER=pixman PANORAMA_NO_HELP=1 PANORAMA_NO_CLOCK=1 XDG_CONFIG_HOME="$ROOT/work/test-config"
PANORAMA_THEME="$T/live" timeout 20 "$OUT/panorama" -s "
	sleep 1; grim $T/red.png
	echo 'desktop: { background: { gradient: [\"#00ff00\", \"#0000ff\"], direction: vertical } }' > $T/live/theme.yaml; sleep 1; grim $T/grad.png
	kill \$PANORAMA_PID" > "$T/log" 2>&1
px() { python3 -c "from PIL import Image; print(Image.open('$1').convert('RGB').getpixel(($2)))"; }
[ "$(px "$T/red.png" 960,1070)" = "(255, 0, 0)" ] && ok "the theme's desktop colour" || no "desktop: $(px "$T/red.png" 960,1070)"
top=$(px "$T/grad.png" 960,2); bot=$(px "$T/grad.png" 960,1077)
case "$top $bot" in "(0, 2"*", 0) (0, "*", 2"*) ok "live reload: an edit to theme.yaml shows at once (a gradient, green to blue)" ;;
	*) no "live reload: top $top bottom $bot" ;; esac
# without inotify (as on 9p, NFS, sshfs): the poll sees an in-place edit
# of the same size, so only the mtime tells
printf 'color: { desktop: "#ff0000" }\nfont: { ui: Ubuntu }\n' > "$T/live/theme.yaml"
PANORAMA_THEME_INOTIFY=0 PANORAMA_THEME="$T/live" timeout 20 "$OUT/panorama" -s "
	sleep 1; grim $T/poll1.png
	echo 'color: { desktop: \"#0000ff\" }' > $T/live/theme.yaml; sleep 3.5; grim $T/poll2.png
	kill \$PANORAMA_PID" > "$T/poll.log" 2>&1
[ "$(px "$T/poll1.png" 960,1070)" = "(255, 0, 0)" ] && [ "$(px "$T/poll2.png" 960,1070)" = "(0, 0, 255)" ] &&
	ok "live reload without inotify: the poll sees the edit" || no "poll reload: $(px "$T/poll2.png" 960,1070)"
# the theme's font when installed; the system sans after the edit dropped it
if ls /usr/share/fonts/truetype/ubuntu/Ubuntu*.ttf >/dev/null 2>&1; then
	grep -q 'font: .*/Ubuntu[^/]*\.ttf' "$T/poll.log" && grep 'font: ' "$T/poll.log" | tail -1 | grep -vq Ubuntu &&
		ok "theme font: Ubuntu by family name, back to the system sans" || no "theme font: $(grep 'font: ' "$T/poll.log")"
else echo "skip theme font: no Ubuntu font"; fi
# the widget gallery (tools/theme-shot): every widget drawn, a theme changes it
PANORAMA_BIN=$OUT/panorama "$ROOT/tools/theme-shot" panorama "$T/g1.png" >/dev/null 2>&1
PANORAMA_BIN=$OUT/panorama "$ROOT/tools/theme-shot" win95 "$T/g2.png" >/dev/null 2>&1
if [ -s "$T/g1.png" ] && [ -s "$T/g2.png" ]; then
	a=$(px "$T/g1.png" 300,260); b=$(px "$T/g2.png" 300,260)   # the normal button
	[ "$a" != "$b" ] && ok "widget gallery: drawn per theme (a button: $a, win95: $b)" || no "gallery: same button $a"
else no "theme-shot made no picture"; fi
"$PT" check "$ROOT/themes/win95" >/dev/null && "$PT" schema | grep -q '^  button.hover.bg  *paint   -> color.hover' &&
	ok "schema: every widget state has a key (button.hover.bg follows color.hover)" || no "schema"
# Existing apps receive theme generations on the state socket, including
# atomic editor saves. A helper with no animation/tick must repaint too.
mkdir -p "$T/app-theme"
echo 'color: { surface: "#102030" }' > "$T/app-theme/theme.yaml"
PANORAMA_THEME="$T/app-theme" timeout 20 "$OUT/panorama" -s "
	$OUT/panorama-help & sleep 2
	wtype -M alt f -m alt; sleep 1
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/app-before.state
	grim $T/app-before.png
	echo 'color: { surface: \"#304050\" }' > $T/app-theme/new.yaml
	mv $T/app-theme/new.yaml $T/app-theme/theme.yaml; sleep 1
	echo get all | nc -U -q1 \$PANORAMA_STATE > $T/app-after.state
	grim $T/app-after.png
	kill \$PANORAMA_PID" > "$T/app.log" 2>&1
[ "$(px "$T/app-before.png" 1800,900)" = "(16, 32, 48)" ] &&
	[ "$(px "$T/app-after.png" 1800,900)" = "(48, 64, 80)" ] &&
	ok "app pixel canvas: themed on launch; atomic edit repaints the running help app" || no "app theme reload: $(cat "$T/app.log" | tail -5)"
a=$(sed -n 's/.*pid=\([0-9]*\) app=panorama-help .*/\1/p' "$T/app-before.state")
b=$(sed -n 's/.*pid=\([0-9]*\) app=panorama-help .*/\1/p' "$T/app-after.state")
[ -n "$a" ] && [ "$a" = "$b" ] && ok "live theme edit keeps the app process" || no "app restarted: $a -> $b"

# an icon theme (apps.icon_theme): the helper looks there first, by index.theme
if [ -f /usr/share/icons/Yaru/index.theme ]; then
	mkdir -p "$T/ir"; chmod 700 "$T/ir"
	r=$(printf 'icon 48 Yaru/folder\nicon 48 Nothere/no-such-icon-xyz\nicon 48 Yaru/no-such-icon-xyz\n' | XDG_RUNTIME_DIR="$T/ir" timeout 10 "$OUT/panorama-icons" | tr '\n' ' ')
	[ "$r" = "done 48 Yaru/folder none 48 Nothere/no-such-icon-xyz none 48 Yaru/no-such-icon-xyz " ] && ok "icon theme: Yaru's folder; an unknown theme or icon is none" || no "icon theme: $r"
fi

# apps.* (appearance.c): the apps Panorama starts get what is installed
if [ -d /usr/share/themes/Yaru-dark ] && [ -d /usr/share/icons/Yaru/cursors ]; then
	GTK_THEME=Before PANORAMA_THEME=ubuntu timeout 20 "$OUT/panorama" -s "env > $T/ubuntu.env; kill \$PANORAMA_PID" > "$T/ubuntu-env.log" 2>&1
	GTK_THEME=Before PANORAMA_THEME=win95 timeout 20 "$OUT/panorama" -s "env > $T/win95.env; kill \$PANORAMA_PID" > "$T/win95-env.log" 2>&1
	grep -qx 'GTK_THEME=Yaru-dark' "$T/ubuntu.env" && grep -qx 'XCURSOR_THEME=Yaru' "$T/ubuntu.env" && grep -q 'pointer: Yaru' "$T/ubuntu-env.log" &&
		grep -qx 'GTK_THEME=Before' "$T/win95.env" &&
		ok "apps.*: ubuntu's Yaru for started apps and the pointer; win95's missing Chicago95 keeps what was there" ||
		no "apps env: $(grep -E '^(GTK_THEME|XCURSOR)' "$T/ubuntu.env" "$T/win95.env" | tr '\n' ' ')"
fi

exit $fail
